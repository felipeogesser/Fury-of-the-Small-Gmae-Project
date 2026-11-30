import math

import numpy as np
import torch
import torch.nn as nn

from arrangement import LINEUP_COUNT, LINEUP_DEFAULT, POST_BEHIND, POST_COUNT
from config import ROUTING_LIFECYCLE, TYPE_CAVALRY
from features import enabled
from geometry import contact_matrix, finite_positions, footprint, melee_contact, present_of
from reserve_pick import rear_spares

ARCHER_NEAREST = 0
ARCHER_FOCUS = 1
ARCHER_COUNTER = 2
ARCHER_CAVALRY = 3
RESERVE_CHOICES = 3
ARCHER_CHOICES = 4
DOCTRINE_SIZES = {"reserve": RESERVE_CHOICES, "archers": ARCHER_CHOICES, "lineup": LINEUP_COUNT, "archer_post": POST_COUNT}
DOCTRINE_KEYS = tuple(DOCTRINE_SIZES)
DOCTRINE_DEFAULTS = {"reserve": 0, "archers": ARCHER_NEAREST, "lineup": LINEUP_DEFAULT, "archer_post": POST_BEHIND}
DEFAULT_BIAS = 3.0

MIN_LINE = 2
BREACH = 350.0
RESERVE_BREACH = 210.0
WAVERING = 4
EXPLOIT_ROUTING = 0.35
FALLBACK_GAP = 180.0
FALLBACK_STEP = 260.0
FIELD_MARGIN = 120.0
SPEAR_GUARD = 500.0
SPEAR_LEASH = 650.0
TEACHER_CAVALRY_ALERT = 800.0
TEACHER_COUNTER_SLACK = 150.0


class DoctrineHead(nn.Module):

    def __init__(self, inputs):
        super().__init__()
        self.layers = nn.ModuleDict({key: nn.Linear(inputs, size) for key, size in DOCTRINE_SIZES.items()})
        for key, layer in self.layers.items():
            nn.init.normal_(layer.weight, std=0.01)
            nn.init.zeros_(layer.bias)
            with torch.no_grad():
                layer.bias[DOCTRINE_DEFAULTS[key]] = DEFAULT_BIAS

    def forward(self, context, own_count):
        return {key: layer(context).unsqueeze(1).expand(-1, own_count, -1) for key, layer in self.layers.items()}


def doctrine_of(knobs):
    if not knobs:
        return dict(DOCTRINE_DEFAULTS)
    return {key: int(knobs.get(key, value)) for key, value in DOCTRINE_DEFAULTS.items()}


def _standing(snapshot, count):
    return present_of(snapshot, count)[:count] & (snapshot["lifecycle_state"][:count].astype(np.int64) != ROUTING_LIFECYCLE)


def _kinds(snapshot, count):
    ranged = snapshot["is_ranged"][:count] > 0.5
    cavalry = (snapshot["battalion_type"][:count].astype(np.int64) == TYPE_CAVALRY) & ~ranged
    return ranged, cavalry


class ReservePlanner:

    def __init__(self):
        self.held = set()
        self.released = set()
        self.last_count = 0

    def plan(self, wanted, candidates, own, opponent, info, rotating=frozenset()):
        count = info.battalion_count
        alive = set(candidates)
        self.held &= alive
        if not candidates:
            return set(self.held)
        x, y = finite_positions(own, info)
        ex, ey = finite_positions(opponent, info)
        engaged = melee_contact(own, opponent, info, count)
        standing = np.flatnonzero(_standing(opponent, count))
        enemy_present = present_of(opponent, count)[:count]
        routing_share = 1.0 - standing.size / max(int(enemy_present.sum()), 1)
        own_ranged, own_cavalry = _kinds(own, count)
        archers = np.flatnonzero(present_of(own, count)[:count] & own_ranged)
        infantry = _standing(own, count) & ~own_ranged & ~own_cavalry
        pinned = (contact_matrix(own, opponent, info, count)[:count, :count] & infantry[:, None]).any(axis=0)
        line_strength = int(infantry.sum())

        for i in list(self.held):
            if engaged[i] and i not in rotating:
                self._release(i)
        if routing_share >= EXPLOIT_ROUTING:
            for i in list(self.held):
                self._release(i)
        if self.held and standing.size:
            guarded = [(x[a], y[a], BREACH) for a in archers] + [(x[i], y[i], RESERVE_BREACH) for i in self.held]
            for j in standing:
                if pinned[j]:
                    continue
                if any(math.hypot(ex[j] - gx, ey[j] - gy) < reach for gx, gy, reach in guarded) and self.held:
                    nearest = min(self.held, key=lambda i: math.hypot(ex[j] - x[i], ey[j] - y[i]))
                    self._release(nearest)
        morale = own["morale_state"].astype(np.int64)
        for k in candidates:
            if self.held and k not in self.held and engaged[k] and morale[k] >= WAVERING:
                self._release(min(self.held, key=lambda i: math.hypot(x[i] - x[k], y[i] - y[k])))
        front = [i for i in candidates if i not in self.held] or list(candidates)
        if line_strength < self.last_count and self.held:
            cx, cy = float(np.median(x[front])), float(np.median(y[front]))
            self._release(min(self.held, key=lambda i: math.hypot(x[i] - cx, y[i] - cy)))
        self.last_count = line_strength
        limit = max(min(int(wanted), len(candidates) - MIN_LINE), 0)
        while len(self.held) > limit:
            self._release(max(self.held))
        fighting = any(engaged[i] for i in candidates)
        if len(self.held) < limit and not fighting:
            spare = [i for i in candidates if i not in self.held and i not in self.released]
            cx, cy = float(np.median(x[candidates])), float(np.median(y[candidates]))
            spare.sort(key=lambda i: math.hypot(x[i] - cx, y[i] - cy))
            if enabled("reserve_in_place"):
                spare = rear_spares(spare, candidates, x, y, ex, ey, standing if standing.size else np.flatnonzero(enemy_present))
            for i in spare[:limit - len(self.held)]:
                self.held.add(i)
        return set(self.held)

    def rotate(self, i, relief):
        self.held.discard(relief)
        self.released.add(relief)
        self.held.add(i)

    def _release(self, i):
        self.held.discard(i)
        self.released.add(i)


class Tactics:

    def __init__(self, own, opponent, info, mode):
        count = info.battalion_count
        self.mode = mode
        self.info = info
        self.x, self.y = finite_positions(own, info)
        self.ex, self.ey = finite_positions(opponent, info)
        self.own_radius = footprint(own)[2]
        self.enemy_radius = footprint(opponent)[2]
        self.standing = np.flatnonzero(_standing(opponent, count))
        self.enemy_ranged, self.enemy_cavalry = _kinds(opponent, count)
        own_ranged, own_cavalry = _kinds(own, count)
        self.archers = np.flatnonzero(present_of(own, count)[:count] & own_ranged)
        infantry = present_of(own, count)[:count] & ~own_ranged & ~own_cavalry
        self.pinned = (contact_matrix(own, opponent, info, count)[:count, :count] & infantry[:, None]).any(axis=0)
        hp = np.clip(opponent["hp"][:count], 0.0, None)
        self.enemy_health = hp / np.maximum(opponent["max_hp"][:count], 1.0)

    def _gap(self, i, j):
        return math.hypot(self.ex[j] - self.x[i], self.ey[j] - self.y[i]) - self.enemy_radius[j]

    def archer_target(self, i, reach):
        in_range = [int(j) for j in self.standing if self._gap(i, j) <= reach]
        if not in_range:
            return -1
        if self.mode == ARCHER_FOCUS:
            preferred = [j for j in in_range if self.pinned[j]]
            if preferred:
                return min(preferred, key=lambda j: (self.enemy_health[j], self._gap(i, j)))
        elif self.mode == ARCHER_COUNTER:
            preferred = [j for j in in_range if self.enemy_ranged[j]]
            if preferred:
                return min(preferred, key=lambda j: self._gap(i, j))
        elif self.mode == ARCHER_CAVALRY:
            preferred = [j for j in in_range if self.enemy_cavalry[j]]
            if preferred:
                return min(preferred, key=lambda j: self._gap(i, j))
        return min(in_range, key=lambda j: self._gap(i, j))

    def archer_fallback(self, i, engaged):
        if engaged:
            return None
        threats = [int(j) for j in self.standing if not self.enemy_ranged[j] and not self.enemy_cavalry[j]
                   and self._gap(i, j) - self.own_radius[i] < FALLBACK_GAP]
        if not threats:
            return None
        j = min(threats, key=lambda k: self._gap(i, k))
        dx, dy = self.x[i] - self.ex[j], self.y[i] - self.ey[j]
        length = math.hypot(dx, dy)
        if length < 1e-6:
            return None
        info = self.info
        goal_x = min(max(self.x[i] + dx / length * FALLBACK_STEP, info.left + FIELD_MARGIN), info.left + info.width - FIELD_MARGIN)
        goal_y = min(max(self.y[i] + dy / length * FALLBACK_STEP, info.top + FIELD_MARGIN), info.top + info.height - FIELD_MARGIN)
        if math.hypot(goal_x - self.x[i], goal_y - self.y[i]) < FALLBACK_STEP / 3.0:
            return None
        return goal_x, goal_y

    def spear_target(self, i, slot_x, slot_y):
        riders = [int(j) for j in self.standing if self.enemy_cavalry[j]]
        if not riders or math.hypot(self.x[i] - slot_x, self.y[i] - slot_y) > SPEAR_LEASH:
            return -1
        guards = [(self.x[i], self.y[i])] + [(self.x[a], self.y[a]) for a in self.archers]

        def threat(j):
            return min(math.hypot(self.ex[j] - gx, self.ey[j] - gy) for gx, gy in guards)

        j = min(riders, key=threat)
        return j if threat(j) < SPEAR_GUARD else -1


def teacher_doctrine(own, opponent, info):
    count = info.battalion_count
    present = present_of(own, count)[:count]
    own_ranged, own_cavalry = _kinds(own, count)
    controllable = own["is_controllable"][:count] > 0.5
    infantry = int((present & controllable & ~own_ranged & ~own_cavalry).sum())
    reserve = 0 if infantry < 4 else 1 if infantry < 7 else 2
    x, y = finite_positions(own, info)
    ex, ey = finite_positions(opponent, info)
    standing = _standing(opponent, count)
    enemy_ranged, enemy_cavalry = _kinds(opponent, count)
    archers = np.flatnonzero(present & own_ranged)
    archers_mode = ARCHER_NEAREST
    if archers.size:
        distance = np.hypot(ex[None, :count] - x[archers, None], ey[None, :count] - y[archers, None])
        reach = own["range"][archers][:, None]
        riders = standing & enemy_cavalry
        shooters = standing & enemy_ranged
        pinned = (contact_matrix(own, opponent, info, count)[:count, :count] & (present & ~own_ranged & ~own_cavalry)[:, None]).any(axis=0)
        if riders.any() and distance[:, riders].min() < TEACHER_CAVALRY_ALERT:
            archers_mode = ARCHER_CAVALRY
        elif shooters.any() and (distance[:, shooters] - reach < TEACHER_COUNTER_SLACK).any():
            archers_mode = ARCHER_COUNTER
        elif (pinned & standing).any():
            archers_mode = ARCHER_FOCUS
    return {"reserve": reserve, "archers": archers_mode}
