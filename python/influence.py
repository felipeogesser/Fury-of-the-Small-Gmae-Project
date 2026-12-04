import numpy as np

from config import ROUTING_LIFECYCLE
from geometry import finite_positions, present_of

CELL = 200.0
SPREAD = 450.0
SECTORS = 3
SECTOR_DEPTH = 2500.0
PROBE_STEP = 60.0
PROBE_REACH = 3000.0


def _strength(snapshot, count):
    standing = present_of(snapshot, count)[:count] & (snapshot["lifecycle_state"][:count].astype(np.int64) != ROUTING_LIFECYCLE)
    return np.where(standing, np.maximum(snapshot["hp"][:count], 0.0), 0.0)


class InfluenceMap:

    def __init__(self, own, enemy, info):
        count = info.battalion_count
        self.info = info
        self.own_x, self.own_y = (values[:count] for values in finite_positions(own, info))
        self.enemy_x, self.enemy_y = (values[:count] for values in finite_positions(enemy, info))
        self.own_strength = _strength(own, count)
        self.enemy_strength = _strength(enemy, count)
        total = max(float(self.own_strength.sum() + self.enemy_strength.sum()), 1.0)
        self.own_strength = self.own_strength / total
        self.enemy_strength = self.enemy_strength / total

    def _field(self, px, py, sx, sy, strength):
        d2 = (px[..., None] - sx) ** 2 + (py[..., None] - sy) ** 2
        return (strength * np.exp(-d2 / (2.0 * SPREAD * SPREAD))).sum(axis=-1)

    def balance(self, px, py):
        px = np.asarray(px, dtype=np.float64)
        py = np.asarray(py, dtype=np.float64)
        return self._field(px, py, self.own_x, self.own_y, self.own_strength) - self._field(px, py, self.enemy_x, self.enemy_y, self.enemy_strength)

    def front_distance(self, px, py, dx, dy):
        steps = np.arange(PROBE_STEP, PROBE_REACH + PROBE_STEP, PROBE_STEP)
        sx = np.asarray(px, dtype=np.float64)[:, None] + np.asarray(dx, dtype=np.float64)[:, None] * steps
        sy = np.asarray(py, dtype=np.float64)[:, None] + np.asarray(dy, dtype=np.float64)[:, None] * steps
        hostile = self.balance(sx, sy) < 0.0
        found = hostile.any(axis=1)
        first = np.argmax(hostile, axis=1)
        return np.where(found, steps[first], np.inf)

    def grid(self):
        info = self.info
        xs = np.arange(info.left + CELL / 2.0, info.left + info.width, CELL)
        ys = np.arange(info.top + CELL / 2.0, info.top + info.height, CELL)
        gx, gy = np.meshgrid(xs, ys)
        return self.balance(gx, gy)

    def sector_pressure(self, cx, cy, forward):
        fx, fy = forward
        lx, ly = -fy, fx
        own_across = (self.own_x - cx) * lx + (self.own_y - cy) * ly
        enemy_across = (self.enemy_x - cx) * lx + (self.enemy_y - cy) * ly
        enemy_ahead = (self.enemy_x - cx) * fx + (self.enemy_y - cy) * fy
        weighted = np.concatenate([own_across[self.own_strength > 0], enemy_across[self.enemy_strength > 0]])
        span = max(float(np.abs(weighted).max()) if weighted.size else 1.0, 1.0)

        def bins(across):
            return np.clip(((across / span + 1.0) / 2.0 * SECTORS).astype(np.int64), 0, SECTORS - 1)

        enemy_bin = bins(enemy_across)
        own_bin = bins(own_across)
        near = (enemy_ahead > -SECTOR_DEPTH / 4.0) & (enemy_ahead < SECTOR_DEPTH)
        enemy = np.bincount(enemy_bin[near], weights=self.enemy_strength[near], minlength=SECTORS)
        own = np.bincount(own_bin, weights=self.own_strength, minlength=SECTORS)
        return enemy, own


PRESSURE_DIM = 2 * SECTORS


def pressure_features(own, enemy, info, mirror):
    field = InfluenceMap(own, enemy, info)
    own_alive = field.own_strength > 0
    enemy_alive = field.enemy_strength > 0
    if not own_alive.any() or not enemy_alive.any():
        return np.zeros(PRESSURE_DIM, dtype=np.float32)
    cx = float(np.average(field.own_x[own_alive], weights=field.own_strength[own_alive]))
    cy = float(np.average(field.own_y[own_alive], weights=field.own_strength[own_alive]))
    tx = float(np.average(field.enemy_x[enemy_alive], weights=field.enemy_strength[enemy_alive]))
    ty = float(np.average(field.enemy_y[enemy_alive], weights=field.enemy_strength[enemy_alive]))
    length = max(float(np.hypot(tx - cx, ty - cy)), 1e-6)
    enemy_share, own_share = field.sector_pressure(cx, cy, ((tx - cx) / length, (ty - cy) / length))
    if mirror:
        enemy_share, own_share = enemy_share[::-1], own_share[::-1]
    return np.concatenate([enemy_share, own_share]).astype(np.float32) * SECTORS
