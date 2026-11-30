import math

import numpy as np

REAR_GAP = 150.0


def rear_spares(spare, candidates, x, y, ex, ey, enemies):
    if not spare or not len(enemies):
        return []
    cx, cy = float(np.mean(x[candidates])), float(np.mean(y[candidates]))
    dx, dy = float(np.mean(ex[enemies])) - cx, float(np.mean(ey[enemies])) - cy
    length = math.hypot(dx, dy)
    if length < 1e-6:
        return []
    fx, fy = dx / length, dy / length
    ahead = {i: (x[i] - cx) * fx + (y[i] - cy) * fy for i in candidates}
    front = max(ahead.values())
    rear = [i for i in spare if front - ahead[i] >= REAR_GAP]
    return sorted(rear, key=lambda i: ahead[i])


def kept_spots(memory, reserve, along_of, behind_of, floor_of):
    for i in list(memory):
        if i not in reserve:
            del memory[i]
    for i in reserve:
        if i not in memory:
            memory[i] = (along_of(i), max(behind_of(i), floor_of(i)))
    return {i: memory[i] for i in reserve}
