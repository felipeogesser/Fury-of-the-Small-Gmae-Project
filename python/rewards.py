import math

import numpy as np

from config import ACTION_ATTACK, FLANK_REAR, MAX_BATTALIONS, ROUTING_LIFECYCLE, TYPE_CAVALRY
from actions import LEASH
from formation import COHESION
from geometry import contact_matrix, crowding, finite_positions, footprint, melee_contact, nearest_distance, present_of
from matchups import advantage
from observation import army_total_hp
from shm_layout import EpisodeResult


def shaping_scale(cfg, update_count):
    progress = min(update_count / max(cfg.anneal_updates, 1), 1.0)
    return max(cfg.floor, 1.0 - progress * (1.0 - cfg.floor))


def terminal_reward(result, side, cfg):
    if result == EpisodeResult.PLAYER_WON:
        return cfg.win if side == 0 else -cfg.win
    if result == EpisodeResult.ENEMY_WON:
        return -cfg.win if side == 0 else cfg.win
    if result in (EpisodeResult.DRAW, EpisodeResult.TIMEOUT):
        return cfg.draw
    return 0.0


class RewardTracker:
    """Collects one reward per battalion over a decision window, both armies at once.

    The army shares the hp trade, routs and the result; each battalion gets its own crowding,
    flank and isolation terms, which is what gives a single battalion credit for keeping its place.

    step runs once per window (at each decision and on the last step), not on every C step: the hp
    and rout terms are differences, so they add up the same, and the shaping terms are a sample
    of the window, which is all the training needs from them."""

    def __init__(self, cfg, info):
        self.cfg = cfg
        self.count = info.battalion_count
        self.info = info
        self.initial_hp = None
        self.previous_fraction = None
        self.previous_routing = None
        self.pending = [np.zeros(MAX_BATTALIONS), np.zeros(MAX_BATTALIONS)]
        self.approach_distance = [np.full(MAX_BATTALIONS, np.nan), np.full(MAX_BATTALIONS, np.nan)]
        self.approach_target = [np.full(MAX_BATTALIONS, -1), np.full(MAX_BATTALIONS, -1)]
        self.stats = {"crowding": [0.0, 0.0], "flank": [0.0, 0.0], "exposed": [0.0, 0.0], "samples": [0, 0], "switches": [0.0, 0.0], "orders": [0, 0], "matchup": [0.0, 0.0],
                      "cavalry_seen": [0, 0], "cavalry_archers": [0, 0], "cavalry_hunting": [0, 0], "cavalry_frontal": [0, 0], "cavalry_engaged": [0, 0], "line": [0.0, 0.0], "line_samples": [0, 0]}

    def step(self, snapshots, scale, books=None):
        count = self.count
        totals = [army_total_hp(snapshot, count) for snapshot in snapshots]
        routing = [snapshot["lifecycle_state"][:count].astype(np.int64) == ROUTING_LIFECYCLE for snapshot in snapshots]
        if self.initial_hp is None:
            self.initial_hp = [max(total, 1e-6) for total in totals]
            self.previous_fraction = [totals[army] / self.initial_hp[army] for army in (0, 1)]
            self.previous_routing = routing
        fraction = [totals[army] / self.initial_hp[army] for army in (0, 1)]
        cfg = self.cfg
        for side in (0, 1):
            other = 1 - side
            own_loss = self.previous_fraction[side] - fraction[side]
            enemy_loss = self.previous_fraction[other] - fraction[other]
            broke = float((routing[other] & ~self.previous_routing[other]).sum())
            lost = float((routing[side] & ~self.previous_routing[side]).sum())
            team = cfg.hp_trade * (enemy_loss - own_loss) + cfg.rout * (broke - lost) / count
            self.pending[side] += team + scale * self._individual(snapshots[side], snapshots[other], side)
            if books is not None:
                self.pending[side] += scale * self._matchup(snapshots[side], snapshots[other], books[side], side)
                self.pending[side] += scale * self._cavalry(snapshots[side], snapshots[other], books[side], side)
                self._count_cavalry_targets(snapshots[side], snapshots[other], books[side], side)
                self._count_line(snapshots[side], snapshots[other], books[side], side)
        self.previous_fraction = fraction
        self.previous_routing = routing

    def _individual(self, snapshot, enemy, side):
        cfg = self.cfg
        count = self.count
        present = present_of(snapshot, count)
        x, y = finite_positions(snapshot, self.info)
        _, _, radius = footprint(snapshot)
        overlap = crowding(x, y, radius, present).sum(axis=1)
        flank_attack = snapshot["flank_attack"].clip(0, FLANK_REAR)
        flank_exposure = snapshot["flank_exposure"].clip(0, FLANK_REAR)
        nearest, _ = nearest_distance(x, y, x, y, present, exclude_self=True)
        cavalry = snapshot["battalion_type"].astype(np.int64) == TYPE_CAVALRY
        engaged = melee_contact(snapshot, enemy, self.info, count)
        isolated = present & ~cavalry & ~engaged & np.isfinite(nearest) & (nearest > cfg.isolation_radii * radius)
        reward = (
            -cfg.crowding * overlap
            + cfg.flank_attack * flank_attack
            - cfg.flank_exposed * flank_exposure
            - cfg.isolation * isolated
        )
        reward[~present] = 0.0
        if present.any():
            self.stats["crowding"][side] += float(overlap[present].mean())
            self.stats["flank"][side] += float((flank_attack[present] > 0).mean())
            self.stats["exposed"][side] += float((flank_exposure[present] > 0).mean())
            self.stats["samples"][side] += 1
        return reward

    def take(self, side, result=None, elapsed=0.0):
        """Reward of the window that just ended for one army, plus the result once the battle is over."""
        reward = self.pending[side] - self.cfg.time * (1.0 + self.cfg.time_growth * elapsed)
        if result is not None and result != EpisodeResult.RUNNING:
            reward += terminal_reward(result, side, self.cfg)
        self.pending[side][:] = 0.0
        return reward.astype(np.float32)

    def _matchup(self, own, enemy, book, side):
        count = self.count
        reward = np.zeros(MAX_BATTALIONS)
        attacking = (book.kind[:count] == ACTION_ATTACK) & present_of(own, count)[:count]
        if not attacking.any():
            return reward
        target = np.clip(book.target[:count], 0, count - 1)
        rows = np.arange(count)
        target_present = present_of(enemy, count)[:count][target]
        x, y = finite_positions(own, self.info)
        ex, ey = finite_positions(enemy, self.info)
        distance = np.hypot(ex[:count][target] - x[:count], ey[:count][target] - y[:count])
        ranged = own["is_ranged"][:count] > 0.5
        fighting = np.where(ranged, distance <= own["range"][:count], contact_matrix(own, enemy, self.info, count)[rows, target])
        fighting &= attacking & target_present
        if not fighting.any():
            return reward
        edge = np.clip(advantage(own, enemy)[:count, :count][rows, target], 0.0, 1.0)
        reward[:count] = np.where(fighting, self.cfg.matchup * edge, 0.0)
        self.stats["matchup"][side] += float(reward[:count].sum())
        return reward

    def _cavalry(self, own, enemy, book, side):
        cfg = self.cfg
        count = self.count
        reward = np.zeros(MAX_BATTALIONS)
        present = present_of(own, count)[:count]
        cavalry = present & (own["battalion_type"][:count].astype(np.int64) == TYPE_CAVALRY) & (own["is_ranged"][:count] < 0.5)
        if not cavalry.any():
            return reward
        engaged = melee_contact(own, enemy, self.info, count)[:count]
        flank = own["flank_attack"][:count].clip(0, FLANK_REAR)
        target = np.clip(book.target[:count], 0, count - 1)
        enemy_live = present_of(enemy, count)[:count] & (enemy["lifecycle_state"][:count].astype(np.int64) != ROUTING_LIFECYCLE)
        target_archers = (book.kind[:count] == ACTION_ATTACK) & enemy_live[target] & (enemy["is_ranged"][:count][target] > 0.5)
        target_cavalry = (book.kind[:count] == ACTION_ATTACK) & (enemy["battalion_type"][:count][target].astype(np.int64) == TYPE_CAVALRY)
        x, y = finite_positions(own, self.info)
        _, _, radius = footprint(own)
        overlap = crowding(x, y, radius, present_of(own, count)).sum(axis=1)[:count]
        hunting = cavalry & contact_matrix(own, enemy, self.info, count)[np.arange(count), target] & target_archers
        chasing = cavalry & target_archers
        ex, ey = finite_positions(enemy, self.info)
        distance = np.hypot(ex[:count][target] - x[:count], ey[:count][target] - y[:count])
        previous = self.approach_distance[side][:count]
        same = chasing & (self.approach_target[side][:count] == target) & np.isfinite(previous)
        closing = np.where(same, (previous - distance) / 1000.0, 0.0)
        self.approach_distance[side][:count] = np.where(chasing, distance, np.nan)
        self.approach_target[side][:count] = np.where(chasing, target, -1)
        frontal = cavalry & engaged & ~target_archers & ~target_cavalry & (flank == 0)
        reward[:count] = np.where(cavalry,
                                  cfg.cavalry_archers * hunting
                                  + cfg.cavalry_approach * closing
                                  + cfg.cavalry_flank * flank * engaged
                                  - cfg.cavalry_frontal * frontal
                                  - cfg.cavalry_crowding * overlap,
                                  0.0)
        self.stats["cavalry_hunting"][side] += int(hunting.sum())
        self.stats["cavalry_frontal"][side] += int(frontal.sum())
        self.stats["cavalry_engaged"][side] += int((cavalry & engaged).sum())
        return reward

    def _count_cavalry_targets(self, own, enemy, book, side):
        count = self.count
        enemy_present = present_of(enemy, count)[:count]
        enemy_ranged = enemy_present & (enemy["is_ranged"][:count] > 0.5)
        enemy_ranged &= enemy["lifecycle_state"][:count].astype(np.int64) != ROUTING_LIFECYCLE
        if not enemy_ranged.any():
            return
        cavalry = present_of(own, count)[:count] & (own["battalion_type"][:count].astype(np.int64) == TYPE_CAVALRY)
        if not cavalry.any():
            return
        target = np.clip(book.target[:count], 0, count - 1)
        hunting = cavalry & (book.kind[:count] == ACTION_ATTACK) & enemy_ranged[target]
        self.stats["cavalry_seen"][side] += int(cavalry.sum())
        self.stats["cavalry_archers"][side] += int(hunting.sum())

    def _count_line(self, own, enemy, book, side):
        count = self.count
        steady = present_of(own, count)[:count] & (own["is_controllable"][:count] > 0.5)
        infantry = steady & (own["is_ranged"][:count] < 0.5) & (own["battalion_type"][:count].astype(np.int64) != TYPE_CAVALRY)
        if not infantry.any():
            return
        x, y = finite_positions(own, self.info)
        engaged = melee_contact(own, enemy, self.info, count)
        holding = 0
        for i in np.flatnonzero(infantry):
            slot = book.line.get(int(i))
            if slot is None:
                continue
            error = math.hypot(x[i] - slot[0], y[i] - slot[1])
            holding += error < COHESION or (engaged[i] and error < LEASH)
        self.stats["line"][side] += holding / int(infantry.sum())
        self.stats["line_samples"][side] += 1

    def charge_switches(self, side, emptiness, controllable):
        self.pending[side] -= self.cfg.switch_cost * emptiness
        self.stats["switches"][side] += float((emptiness > 0.0).sum())
        self.stats["orders"][side] += int(controllable.sum())

    def summary(self, side):
        samples = max(self.stats["samples"][side], 1)
        summary = {key: self.stats[key][side] / samples for key in ("crowding", "flank", "exposed")}
        summary["switching"] = self.stats["switches"][side] / max(self.stats["orders"][side], 1)
        summary["matchup"] = self.stats["matchup"][side]
        summary["line"] = self.stats["line"][side] / max(self.stats["line_samples"][side], 1)
        seen = self.stats["cavalry_seen"][side]
        summary["cavalry_archers"] = self.stats["cavalry_archers"][side] / seen if seen else float("nan")
        engaged = self.stats["cavalry_engaged"][side]
        summary["cavalry_hunting"] = self.stats["cavalry_hunting"][side] / engaged if engaged else float("nan")
        summary["cavalry_frontal"] = self.stats["cavalry_frontal"][side] / engaged if engaged else float("nan")
        return summary
