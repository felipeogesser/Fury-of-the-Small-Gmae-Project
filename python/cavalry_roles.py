import math

import numpy as np

from features import enabled

ROLE_RAIDER = 0
ROLE_GUARD = 1

THREAT_RADIUS = 700.0
CLASH_GAP = 350.0
COUNTER_BONUS = 2000.0
ARCHER_BONUS = 600.0
SCREEN_COST = 350.0
SCREEN_RADIUS = 300.0
WEAK_SHARE = 0.4
BROKEN_SHARE = 0.5
WEAK_COST = 150.0
HAMMER_COST = 300.0
WAVERING = 4
GUARD_OFFSET = 160.0
GUARD_REACH = 450.0
GUARD_SNIPE = 600.0
RAID_OUT = 220.0
RAID_AHEAD = 0.45
RAID_COST = 450.0
REGROUP_SHARE = 0.5


def allowed_missions(field, own, riders, missions, guard, regroup, fallback):
    if not enabled("mission_rules"):
        return missions
    count = len(field.steady)
    share = _share(own["hp"][:count], own["max_hp"][:count])
    outnumbered = len(riders) < int((field.standing & field.enemy_cavalry).sum())
    allowed = dict(missions)
    for i in riders:
        mission = missions.get(i, fallback)
        if (mission == guard and not outnumbered) or (mission == regroup and share[i] >= REGROUP_SHARE):
            allowed[i] = fallback
    return allowed


def _share(hp, max_hp):
    return np.clip(hp / np.maximum(max_hp, 1.0), 0.0, 1.0)


class CavalryRoles:

    def __init__(self, field, own, opponent, riders, missions, guard_mission, hunt_missions, tracker=None):
        count = len(field.steady)
        self.field = field
        self.tracker = tracker
        self.screened = set()
        self.own_share = _share(own["hp"][:count], own["max_hp"][:count])
        self.enemy_share = _share(opponent["hp"][:count], opponent["max_hp"][:count])
        self.enemy_cavalry = np.flatnonzero(field.standing & field.enemy_cavalry)
        archers = np.flatnonzero(field.steady & field.ranged)
        weak = np.flatnonzero(field.steady & ~field.cavalry & ~field.ranged & (self.own_share < WEAK_SHARE))
        self.wards = np.concatenate([archers, weak])
        self.archers = archers
        self.role = {i: ROLE_RAIDER for i in riders}
        guards = [i for i in riders if missions.get(i) == guard_mission]
        candidates = [i for i in riders if missions.get(i) not in hunt_missions]
        if not guards and candidates and self.enemy_cavalry.size and len(riders) < self.enemy_cavalry.size and self.wards.size:
            guards = [min(candidates, key=lambda i: self._distance_to_wards(field.x[i], field.y[i]))]
        for i in guards:
            self.role[i] = ROLE_GUARD

    def _distance_to_wards(self, x, y):
        field = self.field
        if not self.wards.size:
            return math.inf
        return float(np.hypot(field.x[self.wards] - x, field.y[self.wards] - y).min())

    def _anchor(self):
        field = self.field
        pool = self.archers if self.archers.size else self.wards
        if not pool.size:
            return None
        if self.enemy_cavalry.size:
            distances = [(float(np.hypot(field.ex[self.enemy_cavalry] - field.x[k], field.ey[self.enemy_cavalry] - field.y[k]).min()), int(k)) for k in pool]
            return min(distances)[1]
        return int(pool[0])

    def _threat(self, j):
        field = self.field
        return self.wards.size and float(np.hypot(field.x[self.wards] - field.ex[j], field.y[self.wards] - field.ey[j]).min()) - field.enemy_radius[j] < THREAT_RADIUS

    def incoming(self, j):
        if self.tracker is None:
            return False
        field = self.field
        return self.tracker.heading_at(j, field, self.wards) or self.tracker.heading_at(j, field, np.flatnonzero(field.infantry), from_behind=True)

    def _screened(self, j):
        field = self.field
        guards = np.flatnonzero(field.enemy_melee & ~field.pinned)
        return guards.size and float(np.hypot(field.ex[guards] - field.ex[j], field.ey[guards] - field.ey[j]).min()) < SCREEN_RADIUS

    def options(self, i, on_side):
        field = self.field
        options = []
        for j in self.enemy_cavalry:
            j = int(j)
            if j in self.screened and field.gap(i, j) >= CLASH_GAP:
                continue
            if self._threat(j) or field.gap(i, j) < CLASH_GAP or self.incoming(j):
                options.append((field.gap(i, j) - COUNTER_BONUS, j))
        if self.role[i] == ROLE_GUARD:
            return options + self._guard_options(i)
        for j in np.flatnonzero(field.standing & field.enemy_ranged):
            j = int(j)
            options.append((field.gap(i, j) - ARCHER_BONUS + (SCREEN_COST if self._screened(j) else 0.0), j))
        for j in np.flatnonzero(field.enemy_melee):
            j = int(j)
            if field.enemy_spears[j] and not field.pinned[j]:
                continue
            weak = self.enemy_share[j] < WEAK_SHARE or field.enemy_morale[j] >= WAVERING
            broken = field.pinned[j] and self.enemy_share[j] < BROKEN_SHARE
            if weak and on_side(j):
                options.append((field.gap(i, j) + WEAK_COST, j))
            elif broken and on_side(j):
                options.append((field.gap(i, j) + HAMMER_COST, j))
            elif enabled("cavalry_raid") and field.pinned[j] and not field.enemy_spears[j] and on_side(j):
                options.append((field.gap(i, j) + RAID_COST, j))
        return options

    def safe_options(self, i, on_side):
        field = self.field
        options = []
        for j in np.flatnonzero(field.standing & field.enemy_ranged):
            j = int(j)
            if not self._screened(j):
                options.append((field.gap(i, j) - ARCHER_BONUS, j))
        for j in np.flatnonzero(field.enemy_melee):
            j = int(j)
            if field.enemy_spears[j] and not field.pinned[j]:
                continue
            if (self.enemy_share[j] < WEAK_SHARE or field.enemy_morale[j] >= WAVERING) and on_side(j):
                options.append((field.gap(i, j) + WEAK_COST, j))
        return options

    def finishing(self, j):
        return enabled("cavalry_raid") and self.enemy_share[j] < WEAK_SHARE

    def _guard_options(self, i):
        field = self.field
        options = []
        for j in np.flatnonzero(field.standing & ~field.enemy_cavalry):
            j = int(j)
            if field.enemy_spears[j] and not field.pinned[j]:
                continue
            near_ward = self.wards.size and float(np.hypot(field.x[self.wards] - field.ex[j], field.y[self.wards] - field.ey[j]).min()) - field.enemy_radius[j] < GUARD_REACH
            snipe = field.enemy_ranged[j] and field.gap(i, j) < GUARD_SNIPE
            if near_ward or snipe:
                options.append((field.gap(i, j), j))
        return options

    def station(self, i, side):
        if self.role[i] == ROLE_GUARD:
            return self._guard_point(i)
        return self._raid_point(i, side)

    def _guard_point(self, i):
        field = self.field
        k = self._anchor()
        if k is None:
            return None
        if self.enemy_cavalry.size:
            j = int(self.enemy_cavalry[np.argmin(np.hypot(field.ex[self.enemy_cavalry] - field.x[k], field.ey[self.enemy_cavalry] - field.y[k]))])
            dx, dy = field.ex[j] - field.x[k], field.ey[j] - field.y[k]
        else:
            dx, dy = field.forward
        length = math.hypot(dx, dy) or 1.0
        out = field.radius[k] + field.radius[i] + GUARD_OFFSET
        return field.inside(field.x[k] + dx / length * out, field.y[k] + dy / length * out)

    def _raid_point(self, i, side):
        field = self.field
        end = field.line_end(side)
        if end is None:
            return None
        enemies = np.flatnonzero(field.standing)
        if enemies.size:
            front = float((field.ex[enemies] * field.forward[0] + field.ey[enemies] * field.forward[1]).min())
            own = field.x[end] * field.forward[0] + field.y[end] * field.forward[1]
            ahead = max(front - own, 0.0) * RAID_AHEAD
        else:
            ahead = 0.0
        lx, ly = field.lateral
        out = field.radius[end] + field.radius[i] + RAID_OUT
        return field.inside(field.x[end] + lx * side * out + field.forward[0] * ahead,
                            field.y[end] + ly * side * out + field.forward[1] * ahead)
