import math

import numpy as np

from cavalry import StuckWatch
from config import ORDER_ATTACK, ORDER_HOLD, ORDER_MOVE, PACE_RUN, PACE_WALK, ROUTING_LIFECYCLE, TYPE_CAVALRY
from features import enabled
from geometry import contact_matrix, finite_positions, footprint, melee_contact, present_of
from pathing import segment_clear
from cavalry_roles import CavalryRoles, allowed_missions
from motion_tracker import MotionTracker

STATION = 0
STRIKE = 1
ENGAGED = 2
RALLY = 3

COMMIT_STEPS = 40
GIVE_UP_STEPS = 160
COUNTER_BONUS = 2000.0
SUGGESTED_BONUS = 300.0
HAMMER_COST = 200.0
GUARD_RADIUS = 700.0
STATION_GUARD = 600.0
CLASH_GAP = 350.0
HUNT_RADIUS = 1500.0
HAMMER_RADIUS = 1200.0
SCREEN_RADIUS = 300.0
SIDE_SLACK = 250.0
NEAR_GAP = 500.0
PURSUIT_GAP = 400.0
WING_OUT = 200.0
WING_BACK = 60.0
WING_ARRIVE = 90.0
LANE_MARGIN = 60.0
LANE_OUT = 140.0
REAR_MARGIN = 140.0
REAR_ARRIVE = 110.0
REAR_COS = 0.3
RUN_DISTANCE = 500.0
DIRECT_GAP = 300.0
CYCLE_STEPS = 12
CYCLE_LOSS = 0.25
STATION_SPACING = 60.0
WAVERING = 4
RALLY_DISTANCE = 420.0
RALLY_STEPS = 24
RALLY_ARRIVE = 100.0
FIELD_MARGIN = 150.0
FACE_DISTANCE = 1000.0
ENEMY_CLEARANCE = 170.0
FRIEND_CLEARANCE = 40.0
REPLAN_STEPS = 16
WAYPOINT_ARRIVE = 80.0
GOAL_SHIFT = 150.0

MISSION_AUTO = 0
MISSION_GUARD = 1
MISSION_HUNT = 2
MISSION_LOW = 3
MISSION_HIGH = 4
MISSION_HAMMER = 5
MISSION_REGROUP = 6
MISSION_COUNT = 7
FOCUSED = (MISSION_GUARD, MISSION_HUNT, MISSION_HAMMER)
GUARD_OUT = 80.0
GUARD_AHEAD = 120.0


def _unit(dx, dy):
    length = math.hypot(dx, dy)
    if length < 1e-6:
        return 0.0, 0.0
    return dx / length, dy / length


class _Field:

    def __init__(self, own, opponent, info):
        count = info.battalion_count
        self.info = info
        self.x, self.y = finite_positions(own, info)
        self.ex, self.ey = finite_positions(opponent, info)
        self.radius = footprint(own)[2]
        self.enemy_radius = footprint(opponent)[2]
        present = present_of(own, count)[:count]
        enemy_present = present_of(opponent, count)[:count]
        self.steady = present & (own["lifecycle_state"][:count].astype(np.int64) != ROUTING_LIFECYCLE)
        self.enemy_present = enemy_present
        self.standing = enemy_present & (opponent["lifecycle_state"][:count].astype(np.int64) != ROUTING_LIFECYCLE)
        self.ranged = own["is_ranged"][:count] > 0.5
        self.cavalry = (own["battalion_type"][:count].astype(np.int64) == TYPE_CAVALRY) & ~self.ranged
        self.enemy_ranged = opponent["is_ranged"][:count] > 0.5
        self.enemy_cavalry = (opponent["battalion_type"][:count].astype(np.int64) == TYPE_CAVALRY) & ~self.enemy_ranged
        self.enemy_spears = opponent["is_anti_large"][:count] > 0.5
        self.enemy_morale = opponent["morale_state"][:count].astype(np.int64)
        self.controllable = own["is_controllable"][:count] > 0.5
        self.hp = np.clip(own["hp"][:count], 0.0, None)
        self.infantry = self.steady & ~self.ranged & ~self.cavalry
        self.engaged = melee_contact(own, opponent, info, count)[:count]
        self.contacts = contact_matrix(own, opponent, info, count)[:count, :count]
        self.pinned = (self.contacts & self.infantry[:, None]).any(axis=0)
        self.enemy_melee = self.standing & ~self.enemy_ranged & ~self.enemy_cavalry
        own_alive = np.flatnonzero(self.steady)
        enemy_alive = np.flatnonzero(enemy_present)
        own_center = (float(self.x[own_alive].mean()), float(self.y[own_alive].mean())) if own_alive.size else (0.0, 0.0)
        enemy_center = (float(self.ex[enemy_alive].mean()), float(self.ey[enemy_alive].mean())) if enemy_alive.size else (1.0, 0.0)
        self.forward = _unit(enemy_center[0] - own_center[0], enemy_center[1] - own_center[1])
        if self.forward == (0.0, 0.0):
            self.forward = (1.0, 0.0)
        self.lateral = (-self.forward[1], self.forward[0])
        line = np.flatnonzero(self.infantry) if self.infantry.any() else np.flatnonzero(self.steady & ~self.cavalry)
        self.line = line
        if line.size:
            along = self.x[line] * self.forward[0] + self.y[line] * self.forward[1]
            across = self.x[line] * self.lateral[0] + self.y[line] * self.lateral[1]
            pad = self.radius[line]
            self.band = (float((along - pad).min()), float((along + pad).max()), float((across - pad).min()), float((across + pad).max()))
            self.middle = float(np.median(across))
        else:
            self.band = None
            self.middle = float(own_center[0] * self.lateral[0] + own_center[1] * self.lateral[1])

    def across(self, x, y):
        return x * self.lateral[0] + y * self.lateral[1]

    def along(self, x, y):
        return x * self.forward[0] + y * self.forward[1]

    def gap(self, i, j):
        return math.hypot(self.ex[j] - self.x[i], self.ey[j] - self.y[i]) - self.enemy_radius[j] - self.radius[i]

    def inside(self, x, y):
        info = self.info
        return (min(max(x, info.left + FIELD_MARGIN), info.left + info.width - FIELD_MARGIN),
                min(max(y, info.top + FIELD_MARGIN), info.top + info.height - FIELD_MARGIN))

    def line_end(self, side):
        if not self.line.size:
            return None
        across = self.x[self.line] * self.lateral[0] + self.y[self.line] * self.lateral[1]
        return int(self.line[np.argmax(across * side)])

    def crosses_line(self, ax, ay, bx, by):
        if self.band is None:
            return False
        back, front, low, high = self.band
        for t in np.linspace(0.0, 1.0, 12):
            px, py = ax + (bx - ax) * t, ay + (by - ay) * t
            a, c = self.along(px, py), self.across(px, py)
            if back - LANE_MARGIN < a < front + LANE_MARGIN and low - LANE_MARGIN < c < high + LANE_MARGIN:
                return True
        return False

    def obstacles(self, i, target):
        enemies = np.flatnonzero(self.standing)
        enemies = enemies[enemies != target]
        friends = np.flatnonzero(self.steady)
        friends = friends[friends != i]
        reach = self.radius[friends] + self.radius[i]
        friends = friends[np.hypot(self.x[friends] - self.x[i], self.y[friends] - self.y[i]) >= reach + FRIEND_CLEARANCE]
        ox = np.concatenate([self.ex[enemies], self.x[friends]])
        oy = np.concatenate([self.ey[enemies], self.y[friends]])
        radius = np.concatenate([self.enemy_radius[enemies] + self.radius[i] + ENEMY_CLEARANCE,
                                 self.radius[friends] + self.radius[i] + FRIEND_CLEARANCE])
        return ox, oy, radius


class CavalryBrain:

    def __init__(self):
        self.active = enabled("cavalry_brain")
        self.state = {}
        self.since = {}
        self.target = {}
        self.locked = {}
        self.melee = {}
        self.melee_hp = {}
        self.charging = {}
        self.wing = {}
        self.rally = {}
        self.waypoint = {}
        self.goal = {}
        self.route_age = {}
        self.stuck = StuckWatch()
        self.mission = {}
        self.roles = None
        self.tracker = MotionTracker()
        self.screened = set()

    def orders(self, own, opponent, info, router, suggested, missions=None):
        field = _Field(own, opponent, info)
        missions = missions if missions is not None and enabled("cavalry_missions") else {}
        result = {}
        riders = [int(i) for i in np.flatnonzero(field.cavalry & field.steady & field.controllable)]
        missions = allowed_missions(field, own, riders, missions, MISSION_GUARD, MISSION_REGROUP, MISSION_AUTO)
        for i in riders:
            if i not in self.wing:
                self.wing[i] = 1.0 if field.across(field.x[i], field.y[i]) >= field.middle else -1.0
            mission = missions.get(i, MISSION_AUTO)
            if mission == MISSION_LOW:
                self.wing[i] = -1.0
            elif mission == MISSION_HIGH:
                self.wing[i] = 1.0
            self.mission[i] = mission
        if enabled("cavalry_balance"):
            self._balance(field, riders, missions)
        if enabled("cavalry_intercept"):
            self.tracker.update(field)
        self.roles = CavalryRoles(field, own, opponent, riders, missions, MISSION_GUARD, (MISSION_HUNT,), self.tracker if enabled("cavalry_intercept") else None) if enabled("cavalry_roles") else None
        if self.roles is not None:
            self.roles.screened = self.screened
        for i in riders:
            self.since[i] = self.since.get(i, 0) + 1
            result[i] = self._order(i, field, router, suggested.get(i, -1))
        return result

    def _balance(self, field, riders, missions):
        if len(riders) < 2 or not (field.standing & field.enemy_cavalry).any():
            return
        for side in (-1.0, 1.0):
            if any(self.wing[i] == side for i in riders):
                continue
            crowded = [i for i in riders if sum(self.wing[k] == self.wing[i] for k in riders) > 1]
            free = [i for i in crowded if missions.get(i, MISSION_AUTO) not in (MISSION_LOW, MISSION_HIGH)]
            crowded = free or crowded
            if crowded:
                mover = max(crowded, key=lambda i: field.across(field.x[i], field.y[i]) * side)
                self.wing[mover] = side
                self.waypoint.pop(mover, None)

    def _skirmish(self):
        return self.roles is not None and enabled("regroup_skirmish")

    def _alone(self, i, field):
        return not any(wing == -self.wing[i] and k != i and k < len(field.steady) and field.steady[k] and field.cavalry[k] for k, wing in self.wing.items())

    def _threatens_army(self, j, field):
        army = np.flatnonzero(field.steady & ~field.cavalry)
        return army.size and np.hypot(field.x[army] - field.ex[j], field.y[army] - field.ey[j]).min() - field.enemy_radius[j] < GUARD_RADIUS

    def _set(self, i, state):
        if self.state.get(i) != state:
            self.state[i] = state
            self.since[i] = 0
            self.waypoint.pop(i, None)
            if state in (STATION, RALLY):
                self.charging.pop(i, None)

    def _order(self, i, field, router, suggested):
        state = self.state.get(i, STATION)
        if state == RALLY and self.since[i] < RALLY_STEPS:
            rx, ry = self.rally[i]
            if math.hypot(field.x[i] - rx, field.y[i] - ry) > RALLY_ARRIVE:
                return self._move(i, field, router, rx, ry, -1, PACE_RUN)
        if field.engaged[i]:
            if state != ENGAGED:
                self._set(i, ENGAGED)
                self.melee[i] = 0
                self.melee_hp[i] = field.hp[i]
            self.melee[i] += 1
            j = self._melee_target(i, field)
            if j >= 0 and self._should_rally(i, j, field):
                self._start_rally(i, j, field)
                return self._move(i, field, router, *self.rally[i], -1, PACE_RUN)
            if j >= 0:
                return self._attack(field, i, j)
        j = -1 if self.mission.get(i) == MISSION_REGROUP and not self._skirmish() else self._pick(i, field, suggested)
        if j < 0:
            self._set(i, STATION)
            return self._station(i, field, router)
        self._set(i, STRIKE)
        if self.charging.get(i) == j:
            return self._attack(field, i, j)
        if field.enemy_melee[j] and field.pinned[j]:
            return self._hammer(i, j, field, router)
        return self._charge_at(i, j, field, router)

    def _melee_target(self, i, field):
        j = self.target.get(i, -1)
        if j >= 0 and field.contacts[i, j]:
            return j
        touching = np.flatnonzero(field.contacts[i] & field.enemy_present)
        if touching.size:
            return int(touching[0])
        return j if j >= 0 and field.enemy_present[j] else -1

    def _should_rally(self, i, j, field):
        if not enabled("cavalry_cycle"):
            return False
        bleeding = field.hp[i] < self.melee_hp.get(i, field.hp[i]) * (1.0 - CYCLE_LOSS)
        if self.melee[i] < CYCLE_STEPS and not bleeding:
            return False
        if field.enemy_ranged[j] or not field.standing[j] or field.enemy_morale[j] >= WAVERING:
            return False
        if self.roles is not None and self.roles.finishing(j):
            return False
        return True

    def _start_rally(self, i, j, field):
        ux, uy = _unit(field.x[i] - field.ex[j], field.y[i] - field.ey[j])
        if (ux, uy) == (0.0, 0.0):
            ux, uy = -field.forward[0], -field.forward[1]
        self.rally[i] = field.inside(field.x[i] + ux * RALLY_DISTANCE, field.y[i] + uy * RALLY_DISTANCE)
        self._set(i, RALLY)
        self.melee[i] = 0

    def _valid(self, i, j, field):
        if not field.enemy_present[j]:
            return False
        if not field.standing[j]:
            return field.gap(i, j) < PURSUIT_GAP
        return True

    def _on_my_side(self, i, j, field):
        if not enabled("cavalry_station") or field.gap(i, j) < NEAR_GAP:
            return True
        if enabled("cavalry_balance") and (self._alone(i, field) or not (field.standing & field.enemy_cavalry).any()):
            return True
        return (field.across(field.ex[j], field.ey[j]) - field.middle) * self.wing[i] > -SIDE_SLACK

    def _screened(self, j, field):
        guards = np.flatnonzero(field.enemy_melee & ~field.pinned)
        return guards.size and np.hypot(field.ex[guards] - field.ex[j], field.ey[guards] - field.ey[j]).min() < SCREEN_RADIUS

    def _options(self, i, field, suggested):
        mission = self.mission.get(i, MISSION_AUTO)
        if mission == MISSION_REGROUP and self._skirmish():
            return self.roles.safe_options(i, lambda j: self._on_my_side(i, j, field))
        if self.roles is not None and mission != MISSION_HAMMER:
            return self.roles.options(i, lambda j: self._on_my_side(i, j, field))
        if mission in FOCUSED:
            focused = self._focused_options(i, field, mission)
            if focused or mission == MISSION_GUARD or not enabled("cavalry_balance"):
                return focused
        options = []
        archers = np.flatnonzero(field.steady & field.ranged)
        station = self._station_point(i, field)
        for j in np.flatnonzero(field.standing & field.enemy_cavalry):
            near_archers = archers.size and np.hypot(field.x[archers] - field.ex[j], field.y[archers] - field.ey[j]).min() < GUARD_RADIUS
            near_station = station is not None and math.hypot(station[0] - field.ex[j], station[1] - field.ey[j]) < STATION_GUARD
            flanking = enabled("cavalry_balance") and self._threatens_army(j, field) and self._on_my_side(i, j, field)
            if near_archers or near_station or flanking or field.gap(i, j) < CLASH_GAP:
                options.append((field.gap(i, j) - COUNTER_BONUS, int(j)))
        for j in np.flatnonzero(field.standing & field.enemy_ranged):
            if field.gap(i, j) < HUNT_RADIUS and not self._screened(j, field) and self._on_my_side(i, j, field):
                options.append((field.gap(i, j), int(j)))
        for j in np.flatnonzero(field.enemy_melee & field.pinned & ~field.enemy_spears):
            if field.gap(i, j) < HAMMER_RADIUS and self._on_my_side(i, j, field):
                options.append((field.gap(i, j) + HAMMER_COST, int(j)))
        if 0 <= suggested < len(field.standing) and field.standing[suggested] and self._on_my_side(i, suggested, field):
            frontal_spears = field.enemy_spears[suggested] and not field.pinned[suggested]
            screened_archer = field.enemy_ranged[suggested] and self._screened(suggested, field)
            if not frontal_spears and not screened_archer:
                options.append((field.gap(i, suggested) - SUGGESTED_BONUS, int(suggested)))
        return options

    def _focused_options(self, i, field, mission):
        options = [(field.gap(i, int(j)) - COUNTER_BONUS, int(j)) for j in np.flatnonzero(field.standing & field.enemy_cavalry) if field.gap(i, int(j)) < CLASH_GAP]
        if mission == MISSION_GUARD:
            archers = np.flatnonzero(field.steady & field.ranged)
            if not archers.size:
                return options
            for j in np.flatnonzero(field.standing):
                if np.hypot(field.x[archers] - field.ex[j], field.y[archers] - field.ey[j]).min() < GUARD_RADIUS:
                    options.append((field.gap(i, int(j)) - (COUNTER_BONUS if field.enemy_cavalry[j] else 0.0), int(j)))
        elif mission == MISSION_HUNT:
            for j in np.flatnonzero(field.standing & field.enemy_ranged):
                options.append((field.gap(i, int(j)), int(j)))
        else:
            for j in np.flatnonzero(field.enemy_melee & field.pinned & ~field.enemy_spears):
                options.append((field.gap(i, int(j)), int(j)))
        return options

    def _pick(self, i, field, suggested):
        current = self.target.get(i, -1)
        options = self._options(i, field, suggested)
        if (self.mission.get(i, MISSION_AUTO) in FOCUSED or (self.mission.get(i) == MISSION_REGROUP and self._skirmish())) and current not in {j for _, j in options}:
            current = -1
        counters = [option for option in options if option[0] < -COUNTER_BONUS / 2.0]
        if current >= 0 and self._valid(i, current, field) and not counters and self.locked.get(i, 0) < COMMIT_STEPS:
            self.locked[i] = self.locked.get(i, 0) + 1
            return current
        if current >= 0 and self._valid(i, current, field) and not field.standing[current]:
            return current
        if not options:
            self.target.pop(i, None)
            return -1
        _, j = min(options)
        if j != current:
            self.target[i] = j
            self.locked[i] = 0
            self.waypoint.pop(i, None)
        else:
            self.locked[i] = self.locked.get(i, 0) + 1
        return j

    def _station_point(self, i, field):
        if self.roles is not None:
            point = self.roles.station(i, self.wing[i])
            if point is not None:
                return point
        if self.mission.get(i) == MISSION_GUARD:
            point = self._guard_point(i, field)
            if point is not None:
                return point
        side = self.wing[i]
        end = field.line_end(side)
        if end is None:
            return None
        mates = sorted(k for k, wing in self.wing.items() if wing == side and k < len(field.steady) and field.steady[k] and field.cavalry[k])
        rank = mates.index(i) if i in mates else 0
        out = WING_OUT + field.radius[end] + field.radius[i] + rank * (2.0 * field.radius[i] + STATION_SPACING)
        lx, ly = field.lateral
        return field.inside(field.x[end] + lx * side * out - field.forward[0] * WING_BACK,
                            field.y[end] + ly * side * out - field.forward[1] * WING_BACK)

    def _guard_point(self, i, field):
        archers = np.flatnonzero(field.steady & field.ranged)
        if not archers.size:
            return None
        lx, ly = field.lateral
        across = field.x[archers] * lx + field.y[archers] * ly
        end = int(archers[np.argmax(across * self.wing[i])])
        out = field.radius[end] + field.radius[i] + GUARD_OUT
        return field.inside(field.x[end] + lx * self.wing[i] * out + field.forward[0] * GUARD_AHEAD,
                            field.y[end] + ly * self.wing[i] * out + field.forward[1] * GUARD_AHEAD)

    def _station(self, i, field, router):
        point = self._station_point(i, field) if enabled("cavalry_station") else None
        if point is None or math.hypot(field.x[i] - point[0], field.y[i] - point[1]) < WING_ARRIVE:
            return ORDER_HOLD, PACE_WALK, 0, float(field.x[i] + field.forward[0] * FACE_DISTANCE), float(field.y[i] + field.forward[1] * FACE_DISTANCE)
        far = math.hypot(field.x[i] - point[0], field.y[i] - point[1]) > RUN_DISTANCE
        return self._move(i, field, router, point[0], point[1], -1, PACE_RUN if far else PACE_WALK)

    def _pace(self, field, i, j):
        if self.roles is not None and field.enemy_cavalry[j] and self.roles.incoming(j):
            return PACE_RUN
        return PACE_RUN if field.engaged[i] or field.gap(i, j) < RUN_DISTANCE else PACE_WALK

    def _attack(self, field, i, j):
        self.charging[i] = j
        return ORDER_ATTACK, self._pace(field, i, j), j, float(field.ex[j]), float(field.ey[j])

    def _lane(self, i, field, goal_x, goal_y):
        if not enabled("cavalry_lanes") or not field.crosses_line(field.x[i], field.y[i], goal_x, goal_y):
            return None
        side = self.wing[i]
        end = field.line_end(side)
        lx, ly = field.lateral
        out = field.radius[end] + field.radius[i] + LANE_OUT
        return field.inside(field.x[end] + lx * side * out, field.y[end] + ly * side * out)

    def _waypoint(self, i, field, router, goal_x, goal_y, target):
        if self.stuck.stuck(i, field.x[i], field.y[i]):
            self.waypoint.pop(i, None)
            return goal_x, goal_y
        lane = self._lane(i, field, goal_x, goal_y)
        if lane is not None and math.hypot(field.x[i] - lane[0], field.y[i] - lane[1]) > WAYPOINT_ARRIVE:
            goal_x, goal_y = lane
            target = -1
        ox, oy, radius = field.obstacles(i, target)
        if segment_clear(field.x[i], field.y[i], goal_x, goal_y, ox, oy, radius):
            self.waypoint.pop(i, None)
            return goal_x, goal_y
        waypoint = self.waypoint.get(i)
        goal = self.goal.get(i, (goal_x, goal_y))
        age = self.route_age.get(i, REPLAN_STEPS)
        if (waypoint is None or age >= REPLAN_STEPS or math.hypot(field.x[i] - waypoint[0], field.y[i] - waypoint[1]) < WAYPOINT_ARRIVE
                or math.hypot(goal_x - goal[0], goal_y - goal[1]) > GOAL_SHIFT):
            waypoint = router.next_waypoint(field.x[i], field.y[i], goal_x, goal_y, ox, oy, radius)
            self.waypoint[i] = waypoint
            self.goal[i] = (goal_x, goal_y)
            self.route_age[i] = 0
        else:
            self.route_age[i] = age + 1
        return waypoint

    def _move(self, i, field, router, goal_x, goal_y, target, pace):
        wx, wy = self._waypoint(i, field, router, goal_x, goal_y, target)
        return ORDER_MOVE, pace, 0, float(wx), float(wy)

    def _charge_at(self, i, j, field, router):
        if self.roles is not None and self.roles.tracker is not None and self.roles.tracker.moving(j) and field.gap(i, j) > RUN_DISTANCE:
            lx, ly = self.roles.tracker.lead(j, field, i)
            wx, wy = self._waypoint(i, field, router, lx, ly, j)
            return ORDER_MOVE, self._pace(field, i, j), 0, float(wx), float(wy)
        tx, ty = float(field.ex[j]), float(field.ey[j])
        if field.gap(i, j) < DIRECT_GAP:
            return self._attack(field, i, j)
        wx, wy = self._waypoint(i, field, router, tx, ty, j)
        if (wx, wy) == (tx, ty):
            return self._attack(field, i, j)
        return ORDER_MOVE, self._pace(field, i, j), 0, float(wx), float(wy)

    def _hammer(self, i, j, field, router):
        tx, ty = float(field.ex[j]), float(field.ey[j])
        holders = np.flatnonzero(field.contacts[:, j] & field.infantry)
        bx, by = field.forward
        if holders.size:
            bx, by = _unit(tx - float(field.x[holders].mean()), ty - float(field.y[holders].mean()))
            if (bx, by) == (0.0, 0.0):
                bx, by = field.forward
        reach = field.enemy_radius[j] + field.radius[i] + REAR_MARGIN
        if enabled("hammer_side"):
            others = np.flatnonzero(field.standing)
            others = others[others != j]
            sides = [d for d in ((-by, bx), (by, -bx)) if not (np.hypot(field.ex[others] - (tx + d[0] * reach), field.ey[others] - (ty + d[1] * reach)) < field.enemy_radius[others] + field.radius[i]).any()]
            bx, by = min([(bx, by)] + sides, key=lambda d: math.hypot(field.x[i] - (tx + d[0] * reach), field.y[i] - (ty + d[1] * reach)))
        rear_x, rear_y = field.inside(tx + bx * reach, ty + by * reach)
        rx, ry = _unit(field.x[i] - tx, field.y[i] - ty)
        behind = rx * bx + ry * by > REAR_COS
        close = math.hypot(field.x[i] - rear_x, field.y[i] - rear_y) < REAR_ARRIVE
        if (behind and field.gap(i, j) < DIRECT_GAP) or close:
            return self._attack(field, i, j)
        if behind or self.locked.get(i, 0) > GIVE_UP_STEPS:
            ox, oy, radius = field.obstacles(i, j)
            if close or segment_clear(field.x[i], field.y[i], tx, ty, ox, oy, radius):
                return self._attack(field, i, j)
        wx, wy = self._waypoint(i, field, router, rear_x, rear_y, j)
        return ORDER_MOVE, self._pace(field, i, j), 0, float(wx), float(wy)
