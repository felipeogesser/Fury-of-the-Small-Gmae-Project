import numpy as np

from influence import pressure_features
from manager import DEFAULT_ACTIONS, knob_actions, teacher_knobs
from doctrine import teacher_doctrine
from config import (
    ACTION_ATTACK,
    ACTION_FORM_LINE,
    APPROACH_FRONT,
    APPROACH_REAR,
    MAX_BATTALIONS,
    PACE_RUN,
    PACE_WALK,
    ROUTING_LIFECYCLE,
    STANCE_ADVANCE,
    STANCE_ENGAGE,
    STANCE_HOLD,
    TYPE_CAVALRY,
)
from geometry import finite_positions, footprint, present_of

ENGAGE_DISTANCE = 700.0
CAVALRY_REACT = 600.0


def empty_actions():
    actions = {key: np.zeros(MAX_BATTALIONS, dtype=np.int64) for key in ("type", "pace", "dest", "target", "approach", "screen", "stance")}
    actions.update({key: np.full(MAX_BATTALIONS, value, dtype=np.int64) for key, value in DEFAULT_ACTIONS.items()})
    return actions


def _distances(x, y, ex, ey, enemy_present):
    distance = np.hypot(ex[None, :] - x[:, None], ey[None, :] - y[:, None])
    return np.where(enemy_present[None, :], distance, np.inf)


class RushBot:
    """Every battalion charges its nearest enemy: the blob this project is trying to train away from."""

    name = "rush"

    def act(self, own, opponent, info):
        count = info.battalion_count
        x, y = finite_positions(own, info)
        ex, ey = finite_positions(opponent, info)
        distance = _distances(x, y, ex, ey, present_of(opponent, count))
        actions = empty_actions()
        actions["type"][:count] = ACTION_ATTACK
        actions["pace"][:count] = 1
        actions["approach"][:count] = APPROACH_FRONT
        actions["target"][:count] = distance[:count, :count].argmin(axis=1)
        return actions


class LineBot:
    """Forms a line and holds it; once the enemy is close each battalion attacks the enemy in front of it."""

    name = "line"
    flanks = False

    def act(self, own, opponent, info):
        count = info.battalion_count
        x, y = finite_positions(own, info)
        ex, ey = finite_positions(opponent, info)
        present = present_of(own, count)
        enemy_present = present_of(opponent, count)
        distance = _distances(x, y, ex, ey, enemy_present)
        actions = empty_actions()
        actions["type"][:count] = ACTION_FORM_LINE
        if not enemy_present.any():
            return actions
        cavalry = own["battalion_type"][:count].astype(np.int64) == TYPE_CAVALRY
        ranged = own["is_ranged"][:count] > 0.5
        close = distance[:count, :count].min(axis=1) < ENGAGE_DISTANCE
        enemy_cavalry = opponent["battalion_type"][:count].astype(np.int64) == TYPE_CAVALRY
        claimed = np.zeros(MAX_BATTALIONS, dtype=bool)
        for i in np.argsort(distance[:count, :count].min(axis=1)):
            if not present[i]:
                continue
            row = distance[i, :count].copy()
            if ranged[i]:
                if row.min() < own["range"][i]:
                    actions["type"][i] = ACTION_ATTACK
                    actions["target"][i] = int(row.argmin())
                continue
            if cavalry[i]:
                if self.flanks:
                    self._flank(i, actions, own, opponent, x, y, ex, ey, enemy_present, enemy_cavalry, count)
                else:
                    near_cavalry = np.where(enemy_cavalry & enemy_present[:count], row, np.inf)
                    if near_cavalry.min() < CAVALRY_REACT:
                        actions["type"][i] = ACTION_ATTACK
                        actions["target"][i] = int(near_cavalry.argmin())
                continue
            if close[i]:
                # this makes a battalion choose a target which has not been chosen by anyone else yet,
                # so that battalions avoid pilling up into one single target. it also helps maintain battle line
                free = np.where(claimed[:count], row * 3.0, row)
                j = int(free.argmin())
                claimed[j] = True
                actions["type"][i] = ACTION_ATTACK
                actions["target"][i] = j
                actions["pace"][i] = 1
        return actions

    def _flank(self, i, actions, own, opponent, x, y, ex, ey, enemy_present, enemy_cavalry, count):
        horses = np.where(enemy_present[:count] & enemy_cavalry)[0]
        if horses.size:
            targets, approach = horses, APPROACH_FRONT
        else:
            targets = np.where(enemy_present[:count] & (opponent["is_ranged"][:count] < 0.5))[0]
            approach = APPROACH_REAR
            if targets.size == 0:
                targets = np.where(enemy_present[:count])[0]
        j = int(targets[np.argmin(np.hypot(ex[targets] - x[i], ey[targets] - y[i]))])
        actions["type"][i] = ACTION_ATTACK
        actions["target"][i] = j
        actions["pace"][i] = 1
        actions["approach"][i] = approach


class FlankBot(LineBot):
    """The line, plus cavalry that swings round to the enemy's rear."""

    name = "flank"
    flanks = True


DEPLOY_DECISIONS = 5
ENGAGE_GAP = 300.0
PIN_GAP = 120.0
CAVALRY_THREAT = 900.0
SPEAR_GUARD = 500.0
ARCHER_ESCORT = 400.0
ARCHER_PATIENCE = 45


class CommanderBot:
    """The behaviour the network should end up with: the army holds a formation while it deploys,
    advances it as one and engages once the lines meet; spearmen step out against horses near the
    archers, and cavalry counters cavalry, hunts loose archers and hammers pinned enemies in the rear."""

    name = "commander"
    raider = False

    def __init__(self):
        self.episode = None

    def act(self, own, opponent, info):
        if info.episode_index != self.episode:
            self.episode = info.episode_index
            self.decisions = 0
            self.targets = {}
        self.decisions += 1
        count = info.battalion_count
        actions = empty_actions()
        actions["type"][:count] = ACTION_FORM_LINE
        enemy_present = present_of(opponent, count)[:count]
        if not enemy_present.any():
            return actions
        view = _View(own, opponent, info)
        deploying = self.decisions <= DEPLOY_DECISIONS
        outranging = (view.ranged & view.present).sum() > view.enemy_ranged.sum()
        waiting = deploying or (outranging and self.decisions <= ARCHER_PATIENCE and not self.raider)
        contact = np.where(view.present & view.infantry, view.gap.min(axis=1), np.inf).min() < ENGAGE_GAP
        actions["stance"][:] = STANCE_HOLD if waiting else STANCE_ENGAGE if contact else STANCE_ADVANCE
        for key, value in knob_actions({**teacher_knobs(pressure_features(own, opponent, info, False)), **teacher_doctrine(own, opponent, info)}).items():
            actions[key][:] = value
        for i in np.where(view.present & view.infantry & view.spears)[0]:
            guard = view.spear_guard(i)
            if guard >= 0:
                self._attack(actions, i, guard, PACE_WALK, APPROACH_FRONT)
        for i in np.where(view.present & view.cavalry)[0]:
            if deploying and view.cavalry_threat(i) < 0:
                continue
            j, approach = self._cavalry_target(i, view)
            if j >= 0:
                self._attack(actions, i, j, PACE_RUN, approach)
        return actions

    def _cavalry_target(self, i, view):
        previous = self.targets.get(i)
        if previous is not None and view.standing[previous[0]]:
            return previous
        self.targets.pop(i, None)
        threat = view.cavalry_threat(i)
        if threat >= 0:
            return threat, APPROACH_FRONT
        archers = view.enemy_ranged & view.standing
        if not self.raider:
            archers &= view.escort_distance() > ARCHER_ESCORT
        if archers.any():
            return int(np.where(archers, view.distance[i], np.inf).argmin()), APPROACH_FRONT
        hammer = view.standing & ~view.enemy_cavalry & (view.pinned() | self.raider)
        if hammer.any():
            cost = np.where(hammer, view.distance[i], np.inf) * np.where(view.enemy_spears, 2.0, 1.0)
            return int(cost.argmin()), APPROACH_REAR
        return -1, APPROACH_FRONT

    def _attack(self, actions, i, j, pace, approach):
        actions["type"][i] = ACTION_ATTACK
        actions["target"][i] = j
        actions["pace"][i] = pace
        actions["approach"][i] = approach
        if pace == PACE_RUN:
            self.targets[i] = (j, approach)


class RaiderBot(CommanderBot):
    """Plays the way a human exploits a loose army: cavalry rides down every archer it can find,
    escorted or not, then charges the rear of the enemy line while the infantry pushes forward."""

    name = "raider"
    raider = True


class _View:

    def __init__(self, own, opponent, info):
        count = info.battalion_count
        self.x, self.y = finite_positions(own, info)
        self.ex, self.ey = finite_positions(opponent, info)
        self.present = present_of(own, count)[:count]
        enemy_present = present_of(opponent, count)[:count]
        radius = footprint(own)[2]
        enemy_radius = footprint(opponent)[2]
        kind = own["battalion_type"][:count].astype(np.int64)
        self.ranged = own["is_ranged"][:count] > 0.5
        self.cavalry = (kind == TYPE_CAVALRY) & ~self.ranged
        self.infantry = ~self.ranged & ~self.cavalry
        self.spears = own["is_anti_large"][:count] > 0.5
        self.enemy_ranged = (opponent["is_ranged"][:count] > 0.5) & enemy_present
        self.enemy_cavalry = (opponent["battalion_type"][:count].astype(np.int64) == TYPE_CAVALRY) & ~self.enemy_ranged & enemy_present
        self.enemy_spears = (opponent["is_anti_large"][:count] > 0.5) & enemy_present
        self.standing = enemy_present & (opponent["lifecycle_state"][:count].astype(np.int64) != ROUTING_LIFECYCLE)
        self.enemy_present = enemy_present
        self.distance = _distances(self.x, self.y, self.ex, self.ey, present_of(opponent, count))[:count, :count]
        self.gap = self.distance - radius[:count, None] - enemy_radius[None, :count]

    def _to_enemies(self, px, py, mask):
        return np.where(mask, np.hypot(self.ex[:mask.shape[0]] - px, self.ey[:mask.shape[0]] - py), np.inf)

    def cavalry_threat(self, i):
        threat = self._to_enemies(self.x[i], self.y[i], self.enemy_cavalry)
        for a in np.where(self.ranged & self.present)[0]:
            threat = np.minimum(threat, self._to_enemies(self.x[a], self.y[a], self.enemy_cavalry))
        return int(threat.argmin()) if threat.min() < CAVALRY_THREAT else -1

    def spear_guard(self, i):
        if not self.enemy_cavalry.any():
            return -1
        threat = np.where(self.enemy_cavalry, self.distance[i], np.inf)
        for a in np.where(self.ranged & self.present)[0]:
            threat = np.minimum(threat, self._to_enemies(self.x[a], self.y[a], self.enemy_cavalry))
        return int(threat.argmin()) if threat.min() < SPEAR_GUARD else -1

    def escort_distance(self):
        escort = np.full(self.standing.shape[0], np.inf)
        for k in np.where(self.enemy_present & (self.enemy_spears | self.enemy_cavalry) & ~self.enemy_ranged)[0]:
            escort = np.minimum(escort, self._to_enemies(self.ex[k], self.ey[k], self.enemy_present))
        return escort

    def pinned(self):
        near = np.where(self.present[:, None] & self.infantry[:, None], self.gap, np.inf).min(axis=0)
        return self.enemy_present & (near < PIN_GAP)


BOTS = [RushBot(), LineBot(), FlankBot(), CommanderBot(), RaiderBot()]
