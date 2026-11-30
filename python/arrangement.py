from features import enabled
from formation import ROLE_BACK, ROLE_FRONT

LINEUP_DEFAULT = 0
LINEUP_SPEARS_OUT = 1
LINEUP_SPEARS_IN = 2
LINEUP_COUNT = 3

POST_BEHIND = 0
POST_FORWARD = 1
POST_LOW = 2
POST_HIGH = 3
POST_COUNT = 4

FORWARD_GAP = 90.0
WING_GAP = 160.0
WING_BACK = 220.0


def mirror_post(post):
    return {POST_LOW: POST_HIGH, POST_HIGH: POST_LOW}.get(post, post)


def _lateral(slot):
    return -slot[3], slot[2]


def _across(slot):
    lx, ly = _lateral(slot)
    return slot[0] * lx + slot[1] * ly


def _moved(slot, along, across):
    slot_x, slot_y, face_x, face_y, rank_depth = slot
    lx, ly = -face_y, face_x
    return slot_x + face_x * along + lx * across, slot_y + face_y * along + ly * across, face_x, face_y, rank_depth


def arrange(line, roles, spears, engaged, half_width, half_depth, lineup, post):
    if enabled("lineup") and lineup != LINEUP_DEFAULT:
        line = _lineup(line, roles, spears, engaged, lineup)
    if enabled("archer_post") and post != POST_BEHIND:
        line = _post(line, roles, half_width, half_depth, post)
    return line


def _lineup(line, roles, spears, engaged, lineup):
    front = [i for i, slot in line.items() if roles.get(i) == ROLE_FRONT and slot[4] == 0.0]
    if len(front) < 3 or any(engaged[i] for i in front):
        return line
    ordered = sorted(front, key=lambda i: _across(line[i]))
    positions = [line[i] for i in ordered]
    lancers = [i for i in ordered if spears[i]]
    others = [i for i in ordered if not spears[i]]
    if not lancers or not others:
        return line
    middle = (len(positions) - 1) / 2.0
    rank = sorted(range(len(positions)), key=lambda k: abs(k - middle), reverse=lineup == LINEUP_SPEARS_OUT)
    wanted = {}
    for k, i in zip(rank, lancers):
        wanted[k] = i
    rest = iter(others)
    for k in range(len(positions)):
        if k not in wanted:
            wanted[k] = next(rest)
    arranged = dict(line)
    for k, i in wanted.items():
        arranged[i] = positions[k]
    return arranged


def _post(line, roles, half_width, half_depth, post):
    archers = [i for i in line if roles.get(i) == ROLE_BACK]
    front = [i for i in line if roles.get(i) == ROLE_FRONT]
    if not archers or not front:
        return line
    arranged = dict(line)
    if post == POST_FORWARD:
        depth = max(half_depth[i] for i in front) + max(half_depth[i] for i in archers)
        for i in archers:
            arranged[i] = _moved(line[i], 2.0 * depth + FORWARD_GAP, 0.0)
        return arranged
    side = -1.0 if post == POST_LOW else 1.0
    edge = max(_across(line[i]) * side + half_width[i] for i in front)
    inner = min(_across(line[i]) * side - half_width[i] for i in archers)
    shift = edge + WING_GAP - inner
    for i in archers:
        arranged[i] = _moved(line[i], -WING_BACK, side * shift)
    return arranged
