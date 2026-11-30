import math

import numpy as np

SMOOTHING = 0.5
MIN_SPEED = 0.5
LOOKAHEAD = 1500.0
LEAD_LIMIT = 60.0
CLOSE_PASS = 350.0


class MotionTracker:

    def __init__(self):
        self.enemy = {}
        self.enemy_velocity = {}
        self.own = {}
        self.own_speed = {}

    def update(self, field):
        for j in np.flatnonzero(field.enemy_present):
            j = int(j)
            self.enemy_velocity[j] = self._smooth(self.enemy_velocity.get(j), self.enemy.get(j), (float(field.ex[j]), float(field.ey[j])))
            self.enemy[j] = (float(field.ex[j]), float(field.ey[j]))
        for i in np.flatnonzero(field.steady):
            i = int(i)
            point = (float(field.x[i]), float(field.y[i]))
            if i in self.own:
                step = math.hypot(point[0] - self.own[i][0], point[1] - self.own[i][1])
                if step > MIN_SPEED:
                    self.own_speed[i] = max(step, SMOOTHING * self.own_speed.get(i, step) + (1.0 - SMOOTHING) * step)
            self.own[i] = point

    def _smooth(self, velocity, previous, current):
        if previous is None:
            return (0.0, 0.0)
        raw = (current[0] - previous[0], current[1] - previous[1])
        if velocity is None:
            return raw
        return (SMOOTHING * velocity[0] + (1.0 - SMOOTHING) * raw[0], SMOOTHING * velocity[1] + (1.0 - SMOOTHING) * raw[1])

    def moving(self, j):
        vx, vy = self.enemy_velocity.get(j, (0.0, 0.0))
        return math.hypot(vx, vy) > MIN_SPEED

    def lead(self, j, field, i):
        tx, ty = float(field.ex[j]), float(field.ey[j])
        speed = self.own_speed.get(i, 0.0)
        if not self.moving(j) or speed <= MIN_SPEED:
            return tx, ty
        vx, vy = self.enemy_velocity[j]
        t = 0.0
        for _ in range(3):
            px, py = tx + vx * t, ty + vy * t
            t = min(math.hypot(px - field.x[i], py - field.y[i]) / speed, LEAD_LIMIT)
        return field.inside(tx + vx * t, ty + vy * t)

    def heading_at(self, j, field, targets, from_behind=False):
        if not self.moving(j) or not len(targets):
            return False
        vx, vy = self.enemy_velocity[j]
        speed2 = vx * vx + vy * vy
        if from_behind and vx * field.forward[0] + vy * field.forward[1] <= 0.0:
            return False
        dx = field.x[targets] - field.ex[j]
        dy = field.y[targets] - field.ey[j]
        t = np.clip((dx * vx + dy * vy) / speed2, 0.0, None)
        travel = t * math.sqrt(speed2)
        miss = np.hypot(dx - vx * t, dy - vy * t) - field.radius[targets] - field.enemy_radius[j]
        return bool(((travel < LOOKAHEAD) & (miss < CLOSE_PASS)).any())
