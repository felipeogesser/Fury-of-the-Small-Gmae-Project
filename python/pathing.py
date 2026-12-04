import heapq
import math

import numpy as np

from config import ROUTING_LIFECYCLE
from geometry import finite_positions, footprint, present_of

CELL = 110.0
BLOCKED_COST = 25.0
ENEMY_CLEARANCE = 160.0
FRIEND_CLEARANCE = 40.0
TARGET_CLEARANCE = 30.0
NEIGHBOURS = ((1, 0, 1.0), (-1, 0, 1.0), (0, 1, 1.0), (0, -1, 1.0),
              (1, 1, math.sqrt(2.0)), (1, -1, math.sqrt(2.0)), (-1, 1, math.sqrt(2.0)), (-1, -1, math.sqrt(2.0)))


def segment_clear(ax, ay, bx, by, ox, oy, radius):
    if len(ox) == 0:
        return True
    ox = np.asarray(ox, dtype=np.float64)
    oy = np.asarray(oy, dtype=np.float64)
    radius = np.asarray(radius, dtype=np.float64)
    dx = bx - ax
    dy = by - ay
    length2 = dx * dx + dy * dy
    if length2 < 1e-9:
        t = np.zeros_like(ox)
    else:
        t = np.clip(((ox - ax) * dx + (oy - ay) * dy) / length2, 0.0, 1.0)
    px = ax + t * dx - ox
    py = ay + t * dy - oy
    return bool(np.all(px * px + py * py >= radius * radius))


def _standing(snapshot, count):
    return np.flatnonzero(present_of(snapshot, count) & (snapshot["lifecycle_state"].astype(np.int64) != ROUTING_LIFECYCLE))


class Obstacles:

    def __init__(self, own, opponent, info):
        count = info.battalion_count
        x, y = finite_positions(own, info)
        ex, ey = finite_positions(opponent, info)
        self.own_x, self.own_y = x, y
        self.own_radius = footprint(own)[2]
        enemies = _standing(opponent, count)
        friends = _standing(own, count)
        none_e = np.full(len(friends), -1)
        none_f = np.full(len(enemies), -1)
        self.x = np.concatenate([ex[enemies], x[friends]]).astype(np.float64)
        self.y = np.concatenate([ey[enemies], y[friends]]).astype(np.float64)
        self.radius = np.concatenate([footprint(opponent)[2][enemies], self.own_radius[friends]]).astype(np.float64)
        self.clearance = np.concatenate([np.full(len(enemies), ENEMY_CLEARANCE), np.full(len(friends), FRIEND_CLEARANCE)])
        self.enemy = np.concatenate([enemies, none_e])
        self.friend = np.concatenate([none_f, friends])

    def around(self, i, target=-1, keep_target=False):
        reach = self.radius + self.own_radius[i]
        radius = reach + self.clearance
        inside = np.hypot(self.x - self.own_x[i], self.y - self.own_y[i]) < radius
        keep = (self.friend != i) & ~((self.friend >= 0) & inside)
        if target >= 0:
            is_target = self.enemy == target
            if keep_target:
                radius = np.where(is_target, reach + TARGET_CLEARANCE, radius)
            else:
                keep &= ~is_target
        return self.x[keep], self.y[keep], radius[keep]


class Router:

    def __init__(self, left, top, width, height):
        self.left = left
        self.top = top
        self.columns = max(int(math.ceil(width / CELL)), 1)
        self.rows = max(int(math.ceil(height / CELL)), 1)
        self.cell_w = width / self.columns
        self.cell_h = height / self.rows
        columns, rows = np.meshgrid(np.arange(self.columns), np.arange(self.rows))
        self.center_x = (left + (columns.ravel() + 0.5) * self.cell_w).astype(np.float64)
        self.center_y = (top + (rows.ravel() + 0.5) * self.cell_h).astype(np.float64)

    def _cell(self, x, y):
        column = min(max(int((x - self.left) / self.cell_w), 0), self.columns - 1)
        row = min(max(int((y - self.top) / self.cell_h), 0), self.rows - 1)
        return row * self.columns + column

    def _costs(self, ox, oy, radius):
        cost = np.ones(self.columns * self.rows, dtype=np.float64)
        if len(ox) == 0:
            return cost
        dx = self.center_x[:, None] - np.asarray(ox, dtype=np.float64)[None, :]
        dy = self.center_y[:, None] - np.asarray(oy, dtype=np.float64)[None, :]
        inside = (dx * dx + dy * dy < np.asarray(radius, dtype=np.float64)[None, :] ** 2).any(axis=1)
        cost[inside] = BLOCKED_COST
        return cost

    def _search(self, start, goal, cost):
        columns = self.columns
        rows = self.rows
        cost_list = cost.tolist()
        goal_column, goal_row = goal % columns, goal // columns
        best = {start: 0.0}
        came = {start: -1}
        heap = [(0.0, 0.0, start)]
        while heap:
            _, g, node = heapq.heappop(heap)
            if node == goal:
                break
            if g > best.get(node, math.inf):
                continue
            column, row = node % columns, node // columns
            for step_column, step_row, step in NEIGHBOURS:
                next_column = column + step_column
                next_row = row + step_row
                if next_column < 0 or next_row < 0 or next_column >= columns or next_row >= rows:
                    continue
                neighbour = next_row * columns + next_column
                tentative = g + step * 0.5 * (cost_list[node] + cost_list[neighbour])
                if tentative < best.get(neighbour, math.inf):
                    best[neighbour] = tentative
                    came[neighbour] = node
                    heuristic = math.hypot(goal_column - next_column, goal_row - next_row)
                    heapq.heappush(heap, (tentative + heuristic, tentative, neighbour))
        if goal not in came:
            return []
        path = []
        node = goal
        while node != -1:
            path.append(node)
            node = came[node]
        path.reverse()
        return path

    def next_waypoint(self, x, y, goal_x, goal_y, ox, oy, radius):
        if segment_clear(x, y, goal_x, goal_y, ox, oy, radius):
            return goal_x, goal_y
        path = self._search(self._cell(x, y), self._cell(goal_x, goal_y), self._costs(ox, oy, radius))
        if len(path) < 2:
            return goal_x, goal_y
        waypoint = (float(self.center_x[path[1]]), float(self.center_y[path[1]]))
        for node in path[2:-1]:
            candidate = (float(self.center_x[node]), float(self.center_y[node]))
            if not segment_clear(x, y, candidate[0], candidate[1], ox, oy, radius):
                break
            waypoint = candidate
        return waypoint
