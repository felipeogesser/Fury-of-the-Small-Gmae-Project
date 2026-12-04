import json
import math
import os
import sys
from dataclasses import asdict, dataclass, fields

import numpy as np

from config import STANCE_HOLD
from formation import ROLE_BACK, ROLE_FRONT, ROLE_WING, Formation
from geometry import finite_positions, footprint, present_of
from influence import SECTORS

PUSH = 1
HOLD = 0
REFUSE = -1


def project_root():
    if getattr(sys, "frozen", False):
        return os.path.dirname(os.path.dirname(os.path.abspath(sys.executable)))
    return os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")


TUNED_PATH = os.path.join(project_root(), "checkpoints", "flex_constants.json")


@dataclass
class FlexConstants:
    standoff: float = 220.0
    max_bend: float = 350.0
    hold_back: float = 160.0
    refuse_depth: float = 380.0
    cone: float = 0.6
    smoothing: float = 0.5
    slot_speed: float = 60.0
    loose_bend: float = 1.6


def load_constants():
    path = os.environ.get("CGAME_FLEX_CONSTANTS") or TUNED_PATH
    if not os.path.exists(path):
        return FlexConstants()
    with open(path) as source:
        values = json.load(source)
    known = {field.name for field in fields(FlexConstants)}
    return FlexConstants(**{key: float(value) for key, value in values.items() if key in known})


def save_constants(constants, path):
    with open(path, "w") as target:
        json.dump(asdict(constants), target, indent=2)


class FlexibleFormation(Formation):

    def __init__(self, constants=None):
        super().__init__()
        self.constants = constants or load_constants()
        self.knobs = None
        self.previous = {}

    def steer(self, knobs):
        self.knobs = knobs

    def slots(self, roles, own, opponent, info, stance):
        layout = super().slots(roles, own, opponent, info, stance)
        if not layout:
            self.previous = {}
            return layout
        return self._rate_limit(layout)

    def _shape(self, layout, roles, own, opponent, info, stance):
        if not layout or self.forward is None:
            return layout
        fx, fy = self.forward
        lx, ly = -fy, fx
        front = [i for i, slot in layout.items() if roles.get(i) in (ROLE_FRONT, ROLE_BACK) and slot[4] == 0.0 and roles.get(i) != ROLE_WING]
        front = [i for i in front if roles[i] == ROLE_FRONT] or front
        if front:
            offsets = self._offsets(front, layout, own, opponent, info, stance, lx, ly)
            params = {i: layout[i][0] * lx + layout[i][1] * ly for i in front}
            ordered = sorted(front, key=params.get)
            along = np.array([params[i] for i in ordered])
            for i, slot in list(layout.items()):
                if roles.get(i) == ROLE_WING:
                    continue
                shift = offsets[ordered[int(np.argmin(np.abs(along - (slot[0] * lx + slot[1] * ly))))]]
                layout[i] = (slot[0] + fx * shift, slot[1] + fy * shift) + tuple(slot[2:])
        return layout

    def _sector_modes(self, stance):
        if stance == STANCE_HOLD:
            return [HOLD] * SECTORS
        if self.knobs is None:
            return [PUSH] * SECTORS
        return list(self.knobs["sectors"])

    def _offsets(self, front, layout, own, opponent, info, stance, lx, ly):
        c = self.constants
        fx, fy = self.forward
        count = info.battalion_count
        ex, ey = finite_positions(opponent, info)
        standing = present_of(opponent, count)[:count] & (opponent["lifecycle_state"][:count].astype(np.int64) != 2)
        enemies = np.flatnonzero(standing)
        enemy_radius = footprint(opponent)[2]
        half_depth = footprint(own)[1]
        ordered = sorted(front, key=lambda i: layout[i][0] * lx + layout[i][1] * ly)
        modes = self._sector_modes(stance)
        loose = bool(self.knobs and self.knobs["loose"])
        max_bend = c.max_bend * (c.loose_bend if loose else 1.0)
        smoothing = c.smoothing * (0.5 if loose else 1.0)
        raw = np.zeros(len(ordered))
        for k, i in enumerate(ordered):
            sector = min(k * SECTORS // len(ordered), SECTORS - 1)
            mode = modes[sector]
            if mode == REFUSE:
                edge = abs(k - (len(ordered) - 1) / 2.0) / max((len(ordered) - 1) / 2.0, 1.0)
                raw[k] = -c.refuse_depth * (0.5 + 0.5 * edge)
                continue
            if mode == HOLD:
                raw[k] = -c.hold_back
                continue
            if enemies.size == 0:
                continue
            sx, sy = layout[i][0], layout[i][1]
            dx = ex[enemies] - sx
            dy = ey[enemies] - sy
            distance = np.maximum(np.hypot(dx, dy), 1e-6)
            ahead = (dx * fx + dy * fy) / distance > c.cone
            if not ahead.any():
                continue
            gap = float((distance - enemy_radius[enemies] - half_depth[i])[ahead].min())
            raw[k] = min(max(gap - c.standoff, 0.0), max_bend)
        if len(raw) > 2:
            smooth = raw.copy()
            smooth[1:-1] = (1.0 - smoothing) * raw[1:-1] + smoothing * 0.5 * (raw[:-2] + raw[2:])
            raw = smooth
        return {i: float(raw[k]) for k, i in enumerate(ordered)}

    def _rate_limit(self, layout):
        limit = self.constants.slot_speed
        limited = {}
        for i, slot in layout.items():
            before = self.previous.get(i)
            if before is not None:
                dx, dy = slot[0] - before[0], slot[1] - before[1]
                length = math.hypot(dx, dy)
                if length > limit:
                    scale = limit / length
                    slot = (before[0] + dx * scale, before[1] + dy * scale) + tuple(slot[2:])
            limited[i] = slot
        self.previous = {i: (slot[0], slot[1]) for i, slot in limited.items()}
        return limited
