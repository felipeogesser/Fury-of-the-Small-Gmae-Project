import math
from types import SimpleNamespace

import numpy as np

from config import ORDER_ATTACK, ROUTING_LIFECYCLE, TYPE_CAVALRY
from geometry import contact_matrix, finite_positions, footprint, present_of
from motion_tracker import CLOSE_PASS, LOOKAHEAD, MotionTracker

HOLD_GAP = 260.0
NEIGHBOR_GAP = 420.0
DEPTH_BAND = 260.0
BLOCK_GAP = 40.0
BLOCK_SLACK = 120.0
BLOCK_LEASH = 900.0
CHARGE_GAP = 220.0
RESCUE_REACH = 600.0
COVER_SLACK = 80.0
SPEAR_FACTOR = 0.5
HOLE_PENALTY = 600.0
INTERIOR_PENALTY = 300.0
STICKY_BONUS = 200.0
PASS_SHARE = 0.7


class CavalryScreen:

    def __init__(self):
        self.active = True
        self.tracker = MotionTracker()
        self.blocks = {}

    def plan(self, own, opponent, info, free, slots, cavalry_orders):
        scene = self._scene(own, opponent, info)
        self.tracker.update(scene)
        previous = self.blocks
        self.blocks = {}
        threats = sorted(self._threats(scene), key=lambda threat: threat[2])
        taken = set()
        for j, k, urgency, rescue in threats:
            covered = self._covered(scene, j, urgency, cavalry_orders)
            best = None
            for i in free:
                if i in taken:
                    continue
                choice = self._choice(scene, i, j, k, rescue, covered, slots[i], previous.get(i, (-1,))[0] == j)
                if choice is not None and (best is None or choice[0] < best[0]):
                    best = choice + (i,)
            if best is not None:
                cost, qx, qy, charge, i = best
                taken.add(i)
                self.blocks[i] = (j, qx, qy, charge)
        return self.blocks

    def screened(self):
        return {block[0] for block in self.blocks.values()}

    def _scene(self, own, opponent, info):
        count = info.battalion_count
        x, y = finite_positions(own, info)
        ex, ey = finite_positions(opponent, info)
        present = present_of(own, count)[:count]
        enemy_present = present_of(opponent, count)[:count]
        ranged = own["is_ranged"][:count] > 0.5
        cavalry = (own["battalion_type"][:count].astype(np.int64) == TYPE_CAVALRY) & ~ranged
        steady = present & (own["lifecycle_state"][:count].astype(np.int64) != ROUTING_LIFECYCLE)
        enemy_ranged = opponent["is_ranged"][:count] > 0.5
        enemy_cavalry = (opponent["battalion_type"][:count].astype(np.int64) == TYPE_CAVALRY) & ~enemy_ranged
        enemy_standing = enemy_present & (opponent["lifecycle_state"][:count].astype(np.int64) != ROUTING_LIFECYCLE)
        infantry = steady & ~ranged & ~cavalry
        body = np.flatnonzero(infantry) if infantry.any() else np.flatnonzero(steady)
        foes = np.flatnonzero(enemy_standing) if enemy_standing.any() else np.flatnonzero(enemy_present)
        forward = (1.0, 0.0)
        if len(body) and len(foes):
            dx, dy = ex[foes].mean() - x[body].mean(), ey[foes].mean() - y[body].mean()
            length = math.hypot(dx, dy)
            if length > 1e-6:
                forward = (dx / length, dy / length)
        return SimpleNamespace(
            info=info, x=x[:count], y=y[:count], ex=ex[:count], ey=ey[:count],
            radius=footprint(own)[2][:count], enemy_radius=footprint(opponent)[2][:count],
            speed=np.maximum(own["speed"][:count], 1e-6), enemy_speed=np.maximum(opponent["speed"][:count], 1e-6),
            steady=steady, enemy_present=enemy_present, archers=np.flatnonzero(present & ranged),
            infantry=np.flatnonzero(infantry), riders=np.flatnonzero(steady & cavalry),
            spears=own["is_anti_large"][:count] > 0.5,
            enemy_cavalry=np.flatnonzero(enemy_standing & enemy_cavalry), enemy_standing=enemy_standing,
            enemy_foot=np.flatnonzero(enemy_standing & ~enemy_cavalry & ~enemy_ranged),
            contact=contact_matrix(own, opponent, info, count)[:count, :count], forward=forward)

    def _threats(self, scene):
        for j in scene.enemy_cavalry:
            j = int(j)
            hit = [int(k) for k in scene.archers if scene.contact[k, j]]
            if hit:
                yield j, hit[0], 0.0, True
                continue
            k, travel = self._heading(scene, j)
            if k >= 0:
                yield j, k, travel / scene.enemy_speed[j], False

    def _heading(self, scene, j):
        if not self.tracker.moving(j):
            return -1, math.inf
        vx, vy = self.tracker.enemy_velocity[j]
        best, best_travel = -1, math.inf
        behind = vx * scene.forward[0] + vy * scene.forward[1] > 0.0
        for group, needs_behind in ((scene.archers, False), (scene.infantry, True)):
            if needs_behind and not behind:
                continue
            for k in group:
                k = int(k)
                travel, miss = self._approach(scene, j, k, vx, vy)
                if travel < LOOKAHEAD and miss < CLOSE_PASS and travel < best_travel:
                    best, best_travel = k, travel
        return best, best_travel

    def _approach(self, scene, j, k, vx, vy):
        dx, dy = scene.x[k] - scene.ex[j], scene.y[k] - scene.ey[j]
        speed2 = vx * vx + vy * vy
        t = max((dx * vx + dy * vy) / speed2, 0.0)
        miss = math.hypot(dx - vx * t, dy - vy * t) - scene.radius[k] - scene.enemy_radius[j]
        return t * math.sqrt(speed2), miss

    def _covered(self, scene, j, urgency, cavalry_orders):
        for r in scene.riders:
            r = int(r)
            if scene.contact[r, j]:
                return True
            order = cavalry_orders.get(r)
            if order is None or order[0] != ORDER_ATTACK or order[2] != j:
                continue
            gap = math.hypot(scene.ex[j] - scene.x[r], scene.ey[j] - scene.y[r]) - scene.radius[r] - scene.enemy_radius[j]
            if gap / scene.speed[r] <= urgency + COVER_SLACK / scene.speed[r]:
                return True
        return False

    def _choice(self, scene, i, j, k, rescue, covered, slot, sticky):
        holding = any(math.hypot(scene.ex[f] - scene.x[i], scene.ey[f] - scene.y[i]) - scene.enemy_radius[f] - scene.radius[i] < HOLD_GAP for f in scene.enemy_foot)
        interior = self._interior(scene, i)
        if holding and (interior or covered):
            return None
        reach = scene.radius[i] + scene.enemy_radius[j]
        if rescue:
            gap = math.hypot(scene.ex[j] - scene.x[i], scene.ey[j] - scene.y[i]) - reach
            if gap > RESCUE_REACH:
                return None
            qx, qy, needed = scene.ex[j], scene.ey[j], max(gap, 0.0)
        else:
            point = self._block_point(scene, i, j, k)
            if point is None:
                return None
            qx, qy, needed = point
        if math.hypot(qx - slot[0], qy - slot[1]) > BLOCK_LEASH or not self._clear(scene, i, j, k, qx, qy):
            return None
        cost = needed * (SPEAR_FACTOR if scene.spears[i] else 1.0) + (HOLE_PENALTY if holding else 0.0) + (INTERIOR_PENALTY if interior else 0.0) - (STICKY_BONUS if sticky else 0.0)
        charge = rescue or math.hypot(scene.ex[j] - scene.x[i], scene.ey[j] - scene.y[i]) - reach < CHARGE_GAP
        return cost, float(qx), float(qy), charge

    def _block_point(self, scene, i, j, k):
        sx, sy = scene.ex[j], scene.ey[j]
        dx, dy = scene.x[k] - sx, scene.y[k] - sy
        length = math.hypot(dx, dy)
        if length < 1e-6:
            return None
        ux, uy = dx / length, dy / length
        limit = max(length - scene.radius[k] - scene.radius[i] - BLOCK_GAP, 0.0)
        along = min(max((scene.x[i] - sx) * ux + (scene.y[i] - sy) * uy, 0.0), limit)
        qx = min(max(sx + ux * along, scene.info.left), scene.info.left + scene.info.width)
        qy = min(max(sy + uy * along, scene.info.top), scene.info.top + scene.info.height)
        needed = math.hypot(qx - scene.x[i], qy - scene.y[i])
        rider_run = max(along - scene.enemy_radius[j] - scene.radius[i], 0.0)
        if needed > rider_run * scene.speed[i] / scene.enemy_speed[j] + BLOCK_SLACK:
            return None
        return qx, qy, needed

    def _clear(self, scene, i, j, k, qx, qy):
        own = scene.steady.copy()
        own[[i, k]] = False
        enemy = scene.enemy_standing.copy()
        enemy[j] = False
        ox = np.concatenate([scene.x[own], scene.ex[enemy]])
        oy = np.concatenate([scene.y[own], scene.ey[enemy]])
        radius = np.concatenate([scene.radius[own], scene.enemy_radius[enemy]]) + scene.radius[i] * PASS_SHARE
        ax, ay = scene.x[i], scene.y[i]
        dx, dy = qx - ax, qy - ay
        length2 = dx * dx + dy * dy
        if length2 < 1e-9 or not len(ox):
            return True
        t = np.clip(((ox - ax) * dx + (oy - ay) * dy) / length2, 0.0, 1.0)
        return bool((np.hypot(ax + dx * t - ox, ay + dy * t - oy) >= radius).all())

    def _interior(self, scene, i):
        fx, fy = scene.forward
        left = right = False
        for m in scene.infantry:
            m = int(m)
            if m == i:
                continue
            dx, dy = scene.x[m] - scene.x[i], scene.y[m] - scene.y[i]
            if abs(dx * fx + dy * fy) > DEPTH_BAND:
                continue
            side = dx * -fy + dy * fx
            if 0.0 < side < NEIGHBOR_GAP:
                left = True
            elif -NEIGHBOR_GAP < side < 0.0:
                right = True
        return left and right
