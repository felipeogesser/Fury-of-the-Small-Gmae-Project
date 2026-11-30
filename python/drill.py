import math

from features import enabled

DRILL_LINE = 0
DRILL_PRESS = 1
DRILL_BACK = 2
DRILL_FLANK = 3
DRILL_ROTATE = 4
DRILL_COUNT = 5

PRESS_STEP = 120.0
PRESS_REACH = 1.6
BACK_STEP = 150.0
BACK_REACH = 0.5
ARCHER_PRESS_STEP = 200.0
ARCHER_BACK_STEP = 150.0
FLANK_WATCH = 500.0
FRONT_COS = 0.5
ROTATE_STEPS = 48


def drill_mode(mode):
    return mode if enabled("unit_drill") else DRILL_LINE


def shifted_slot(slot, mode, ranged):
    slot_x, slot_y, face_x, face_y, rank_depth = slot
    if mode == DRILL_PRESS:
        step = ARCHER_PRESS_STEP if ranged else PRESS_STEP
    elif mode == DRILL_BACK:
        step = -(ARCHER_BACK_STEP if ranged else BACK_STEP)
    else:
        return slot
    return slot_x + face_x * step, slot_y + face_y * step, face_x, face_y, rank_depth


def reach_scale(mode):
    if mode == DRILL_PRESS:
        return PRESS_REACH
    if mode == DRILL_BACK:
        return BACK_REACH
    return 1.0


def flank_threat(x, y, face_x, face_y, own_radius, candidates, ex, ey, enemy_radius):
    best, best_gap = -1, math.inf
    for j in candidates:
        dx, dy = ex[j] - x, ey[j] - y
        distance = math.hypot(dx, dy)
        gap = distance - enemy_radius[j] - own_radius
        if gap > FLANK_WATCH or distance < 1e-6:
            continue
        if (dx * face_x + dy * face_y) / distance > FRONT_COS:
            continue
        if gap < best_gap:
            best, best_gap = j, gap
    return best


class Rotation:

    def __init__(self):
        self.left = {}
        self.partner = {}
        self.pending = set()

    def tick(self):
        self.left = {i: steps - 1 for i, steps in self.left.items() if steps > 1}
        self.partner = {i: p for i, p in self.partner.items() if i in self.left}
        self.pending = set()

    def request(self, i):
        if i not in self.left:
            self.pending.add(i)

    def exchange(self, line, fresh, x, y):
        for i in sorted(self.pending):
            taken = set(self.partner) | set(self.partner.values())
            if i not in line or i in taken:
                continue
            behind = [k for k in fresh if k in line and k not in taken and line[k][4] > 0.0]
            if not behind:
                continue
            self.partner[i] = min(behind, key=lambda k: math.hypot(x[k] - x[i], y[k] - y[i]))
            self.left[i] = ROTATE_STEPS
        self.pending = set()
        exchanged = dict(line)
        for i, p in self.partner.items():
            if i in line and p in line:
                exchanged[i], exchanged[p] = line[p], line[i]
        return exchanged

    def rotating(self):
        return set(self.left)

    def swap(self, i, held, x, y):
        if i in self.left or not held:
            return None
        relief = min(held, key=lambda k: math.hypot(x[k] - x[i], y[k] - y[i]))
        self.left[i] = ROTATE_STEPS
        return relief
