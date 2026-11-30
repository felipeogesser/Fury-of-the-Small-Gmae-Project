import math

import numpy as np

from config import ROUTING_LIFECYCLE, STANCE_HOLD, TYPE_CAVALRY
from features import enabled
from geometry import facing_vectors, finite_positions, footprint, melee_contact, present_of
from reserve_pick import kept_spots

ROLE_FRONT = 0
ROLE_BACK = 1
ROLE_WING = 2
ROLE_RESERVE = 3

LINE_GAP = 50.0
RANK_GAP = 80.0
WING_GAP = 90.0
WING_SETBACK = 140.0
RESERVE_GAP = 120.0
ADVANCE_STEP = 120.0
COHESION = 160.0
STRAGGLER = 600.0
DRIFT = 600.0
ANCHOR_MARGIN = 250.0
AHEAD_COS = 0.7
STALL_STEPS = 40
EDGE_MARGIN = 60.0
STOP_GAP = 220.0
TURN_RATE = 0.06


def _unit(dx, dy):
    length = math.hypot(dx, dy)
    if length < 1e-6:
        return None
    return dx / length, dy / length


def role_of(own, i, reserve):
    if reserve:
        return ROLE_RESERVE
    if own["is_ranged"][i] > 0.5:
        return ROLE_BACK
    if int(own["battalion_type"][i]) == TYPE_CAVALRY:
        return ROLE_WING
    return ROLE_FRONT


class Formation:

    def __init__(self):
        self.anchor = None
        self.forward = None
        self.bounds = None
        self.waited = 0
        self.ranks = {}
        self.reserve_spots = {}

    def slots(self, roles, own, opponent, info, stance):
        steady = own["lifecycle_state"].astype(np.int64) != ROUTING_LIFECYCLE
        roles = {i: role for i, role in roles.items() if steady[i]}
        if not roles:
            self.anchor = None
            return {}
        count = info.battalion_count
        x, y = finite_positions(own, info)
        half_width, half_depth, _ = footprint(own)
        ex, ey = finite_positions(opponent, info)
        enemy_radius = footprint(opponent)[2]
        standing = present_of(opponent, count) & (opponent["lifecycle_state"].astype(np.int64) != ROUTING_LIFECYCLE)
        enemies = np.flatnonzero(standing[:count])
        if enemies.size == 0:
            enemies = np.flatnonzero(present_of(opponent, count)[:count])
        members = list(roles)
        front = [i for i in members if roles[i] == ROLE_FRONT] or [i for i in members if roles[i] == ROLE_BACK]
        self.bounds = (info.left, info.top, info.left + info.width, info.top + info.height)
        core = front or members
        centre = (float(np.median(x[core])), float(np.median(y[core])))
        if self.anchor is None:
            fx, fy = facing_vectors(own["facing"][members])
            self.forward = _unit(float(np.mean(fx)), float(np.mean(fy))) or (1.0, 0.0)
        if self.anchor is None or math.hypot(self.anchor[0] - centre[0], self.anchor[1] - centre[1]) > DRIFT:
            self.anchor = self._inside(centre)
        ahead = self._ahead(enemies, ex, ey)
        if ahead.size:
            self._turn_towards(float(np.mean(ex[enemies])), float(np.mean(ey[enemies])))
        elif enemies.size:
            closest = int(enemies[np.argmin(np.hypot(ex[enemies] - self.anchor[0], ey[enemies] - self.anchor[1]))])
            self._turn_towards(float(ex[closest]), float(ey[closest]))
        layout = self._shape(self._layout(roles, front, x, y, half_width, half_depth), roles, own, opponent, info, stance)
        cohesive = self._cohesive(layout, front, x, y, melee_contact(own, opponent, info, count))
        self.waited = 0 if cohesive or stance == STANCE_HOLD else self.waited + 1
        ahead = self._ahead(enemies, ex, ey)
        if stance != STANCE_HOLD and ahead.size and (cohesive or self.waited > STALL_STEPS):
            gap = np.hypot(ex[ahead] - self.anchor[0], ey[ahead] - self.anchor[1]) - enemy_radius[ahead]
            depth = max((half_depth[i] for i in front), default=0.0)
            room = float(gap.min()) - depth - STOP_GAP
            if room > 0.0:
                step = min(ADVANCE_STEP, room)
                self.anchor = self._inside((self.anchor[0] + self.forward[0] * step, self.anchor[1] + self.forward[1] * step))
                self.waited = 0
                layout = self._shape(self._layout(roles, front, x, y, half_width, half_depth), roles, own, opponent, info, stance)
        return layout

    def _shape(self, layout, roles, own, opponent, info, stance):
        return layout

    def _chord(self, lx, ly, margin):
        left, top, right, bottom = self.bounds
        ax, ay = self.anchor
        rooms = []
        for sign in (1.0, -1.0):
            dx, dy = lx * sign, ly * sign
            room = math.inf
            if dx > 1e-6:
                room = min(room, (right - margin - ax) / dx)
            elif dx < -1e-6:
                room = min(room, (left + margin - ax) / dx)
            if dy > 1e-6:
                room = min(room, (bottom - margin - ay) / dy)
            elif dy < -1e-6:
                room = min(room, (top + margin - ay) / dy)
            rooms.append(max(room, 0.0))
        return rooms[0], rooms[1]

    def _ahead(self, enemies, ex, ey):
        if enemies.size == 0:
            return enemies
        dx = ex[enemies] - self.anchor[0]
        dy = ey[enemies] - self.anchor[1]
        length = np.maximum(np.hypot(dx, dy), 1e-6)
        return enemies[(dx * self.forward[0] + dy * self.forward[1]) / length > AHEAD_COS]

    def _inside(self, point):
        left, top, right, bottom = self.bounds
        return (min(max(point[0], left + ANCHOR_MARGIN), right - ANCHOR_MARGIN),
                min(max(point[1], top + ANCHOR_MARGIN), bottom - ANCHOR_MARGIN))

    def _turn_towards(self, target_x, target_y):
        wanted = _unit(target_x - self.anchor[0], target_y - self.anchor[1])
        if wanted is None:
            return
        current = math.atan2(self.forward[1], self.forward[0])
        delta = (math.atan2(wanted[1], wanted[0]) - current + math.pi) % (2.0 * math.pi) - math.pi
        angle = current + max(-TURN_RATE, min(TURN_RATE, delta))
        self.forward = (math.cos(angle), math.sin(angle))

    def _cohesive(self, layout, front, x, y, engaged):
        error = [math.hypot(x[i] - layout[i][0], y[i] - layout[i][1]) for i in front if not engaged[i]]
        return max((e for e in error if e < STRAGGLER), default=0.0) < COHESION

    def _layout(self, roles, front, x, y, half_width, half_depth):
        fx, fy = self.forward
        lx, ly = -fy, fx
        ax, ay = self.anchor

        def offset(i):
            return (x[i] - ax) * lx + (y[i] - ay) * ly

        def place(i, along, behind, rank_depth=0.0):
            margin = max(half_width[i], half_depth[i]) + EDGE_MARGIN
            left, top, right, bottom = self.bounds
            slot_x = min(max(ax + lx * along - fx * behind, left + margin), right - margin)
            slot_y = min(max(ay + ly * along - fy * behind, top + margin), bottom - margin)
            return slot_x, slot_y, fx, fy, rank_depth

        widest = max((max(half_width[i], half_depth[i]) for i in roles), default=0.0)
        room_plus, room_minus = self._chord(lx, ly, widest + EDGE_MARGIN)

        def width(rank):
            return sum(2.0 * half_width[i] for i in rank) + LINE_GAP * max(len(rank) - 1, 0)

        def row(rank, behind, out, rank_depth=0.0):
            rank = sorted(rank, key=offset)
            total = width(rank)
            cursor = min(max(-total / 2.0, -room_minus), room_plus - total)
            for i in rank:
                out[i] = place(i, cursor + half_width[i], behind + half_depth[i], rank_depth)
                cursor += 2.0 * half_width[i] + LINE_GAP
            return total / 2.0

        def block(group, behind, out):
            group = sorted(group, key=offset)
            count = max(1, math.ceil(width(group) / max(room_plus + room_minus, 1.0)))
            depth = 2.0 * max(half_depth[i] for i in group)
            key = (frozenset(group), count)
            if key not in self.ranks:
                if len(self.ranks) > 16:
                    self.ranks.clear()
                self.ranks[key] = [group[k::count] for k in range(count)]
            reach = 0.0
            for k, members in enumerate(self.ranks[key]):
                reach = max(reach, row(members, behind + k * (depth + RANK_GAP), out, k * (depth + RANK_GAP)))
            return reach, behind + count * depth + (count - 1) * RANK_GAP

        layout = {}
        front_set = set(front)
        back = [i for i in roles if roles[i] == ROLE_BACK and i not in front_set]
        wings = sorted([i for i in roles if roles[i] == ROLE_WING], key=offset)
        reserve = [i for i in roles if roles[i] == ROLE_RESERVE]
        reach, back_depth = block(front, 0.0, layout) if front else (0.0, 0.0)
        back_depth += RANK_GAP
        front_end = back_depth
        if back:
            _, back_depth = block(back, back_depth, layout)
        if reserve and enabled("reserve_in_place"):
            behind_of = lambda i: -((x[i] - ax) * fx + (y[i] - ay) * fy)
            for i, spot in kept_spots(self.reserve_spots, reserve, offset, behind_of, lambda i: front_end + half_depth[i]).items():
                layout[i] = place(i, *spot)
        elif reserve:
            block(reserve, back_depth + RESERVE_GAP, layout)
        low, high = wings[:len(wings) // 2], wings[len(wings) // 2:]
        for side, wing in ((-1.0, list(reversed(low))), (1.0, high)):
            cursor = reach + WING_GAP
            for i in wing:
                layout[i] = place(i, side * (cursor + half_width[i]), WING_SETBACK + half_depth[i])
                cursor += 2.0 * half_width[i] + WING_GAP
        return layout
