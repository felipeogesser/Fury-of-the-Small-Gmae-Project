import math

import numpy as np

from config import (
    ACTION_ADVANCE,
    ACTION_ATTACK,
    ACTION_COUNT,
    ACTION_FORM_LINE,
    ACTION_HOLD,
    ACTION_KEEP,
    ACTION_MOVE,
    ACTION_SCREEN,
    APPROACH_COUNT,
    APPROACH_FRONT,
    APPROACH_LEFT,
    APPROACH_REAR,
    APPROACH_RIGHT,
    DEST_GRID_X,
    DEST_GRID_Y,
    GENERAL_LEAD,
    MAX_BATTALIONS,
    ORDER_ATTACK,
    ORDER_HOLD,
    ORDER_MOVE,
    PACE_RUN,
    PACE_WALK,
    ROUTING_LIFECYCLE,
    STANCE_COUNT,
    STANCE_HOLD,
    TYPE_CAVALRY,
)
from geometry import QUARTER, facing_vectors, finite_positions, footprint, melee_contact, present_of
from formation import ROLE_RESERVE, ROLE_WING, role_of
from flex_formation import FlexibleFormation
from manager import Knobs
from doctrine import ReservePlanner, Tactics, doctrine_of
from cavalry import StuckWatch
from cavalry_brain import MISSION_HIGH, MISSION_LOW, CavalryBrain
from features import enabled
from drill import DRILL_FLANK, DRILL_LINE, DRILL_ROTATE, Rotation, drill_mode, flank_threat, reach_scale, shifted_slot
from arrangement import arrange
from cohesion import CRISIS_KNOBS, Cohesion
from pathing import Obstacles, Router, segment_clear
from cavalry_screen import CavalryScreen

PACE_CHOICES = (PACE_WALK, PACE_RUN)
ORDER_FEATURE_DIM = ACTION_COUNT + APPROACH_COUNT + 4 + STANCE_COUNT
SWITCH_REFILL = 0.05
SWITCH_DRAIN = 0.25
DETACH_PRICE = 2.0
FORMATION_KINDS = (ACTION_FORM_LINE, ACTION_ADVANCE)
FREE_DETACH_KINDS = FORMATION_KINDS + (ACTION_ATTACK,)

ARRIVE_RADIUS = 50.0 # general this close to his destination has arrived
FLANK_MARGIN = 150.0 # how wide of the target a flanking battalion swings
FLANK_GIVE_UP_STEPS = 160 # 40 s: a flank that has not got round attacks straight in
SCREEN_GAP = 60.0 # space between a screen and the battalion it covers
SCREEN_INTERCEPT = 250.0 # a screen charges threats that come this close to it
FRONT_COS = 0.5 # same sectors as flank.c
REAR_COS = -0.5
FACE_DISTANCE = 1000.0 # hold destinations sit this far ahead, only their direction matters
ROUTE_REPLAN_STEPS = 8
ROUTE_ARRIVE = 120.0
ROUTE_GOAL_SHIFT = 150.0
MIN_ORDER_STEPS = 16
ATTACK_LOCK_STEPS = 80
STANCE_LOCK_STEPS = 40
STANCE_REACH = (160.0, 300.0, 450.0)
RESERVE_REACH = 120.0
WING_GUARD = 600.0
WING_HUNT = 700.0
LEASH = 450.0
STICKY_REACH = 1.5
CHARGE_DISTANCE = 380.0
RUN_TO_SLOT = 400.0


def _unit(dx, dy, fallback_x=1.0, fallback_y=0.0):
    length = math.hypot(dx, dy)
    if length < 1e-6:
        return fallback_x, fallback_y
    return dx / length, dy / length


class OrderBook:
    """Macro orders of one army, carried out every C step until the network replaces them."""

    def __init__(self):
        self.kind = np.full(MAX_BATTALIONS, ACTION_FORM_LINE, dtype=np.int64)
        self.pace = np.zeros(MAX_BATTALIONS, dtype=np.int64)
        self.target = np.zeros(MAX_BATTALIONS, dtype=np.int64)
        self.approach = np.zeros(MAX_BATTALIONS, dtype=np.int64)
        self.friend = np.zeros(MAX_BATTALIONS, dtype=np.int64)
        self.dest_x = np.zeros(MAX_BATTALIONS, dtype=np.float64)
        self.dest_y = np.zeros(MAX_BATTALIONS, dtype=np.float64)
        self.age = np.zeros(MAX_BATTALIONS, dtype=np.int64)
        self.committed = np.zeros(MAX_BATTALIONS, dtype=bool)
        self.bucket = np.ones(MAX_BATTALIONS, dtype=np.float64)
        self.route_x = np.zeros(MAX_BATTALIONS, dtype=np.float64)
        self.route_y = np.zeros(MAX_BATTALIONS, dtype=np.float64)
        self.route_goal_x = np.zeros(MAX_BATTALIONS, dtype=np.float64)
        self.route_goal_y = np.zeros(MAX_BATTALIONS, dtype=np.float64)
        self.route_age = np.full(MAX_BATTALIONS, ROUTE_REPLAN_STEPS, dtype=np.int64)
        self.router = None
        self.router_bounds = None
        self.lock = np.zeros(MAX_BATTALIONS, dtype=np.int64)
        self.formation = FlexibleFormation()
        self.knobs = Knobs()
        self.reserves = ReservePlanner()
        self.stuck = StuckWatch()
        self.cavalry = CavalryBrain()
        self.cohesion = Cohesion()
        self.line = {}
        self.formation_target = np.full(MAX_BATTALIONS, -1, dtype=np.int64)
        self.stance = STANCE_HOLD
        self.stance_age = STANCE_LOCK_STEPS
        self.drill = np.zeros(MAX_BATTALIONS, dtype=np.int64)
        self.mission = np.zeros(MAX_BATTALIONS, dtype=np.int64)
        self.rotation = Rotation()
        self.screen = CavalryScreen()

    def mark_scripted(self):
        self.cavalry.active = False
        self.cohesion.active = False
        self.screen.active = False

    def apply(self, actions, info, mirror, mask):
        """actions use the network's frame: mirrored x for side 1, so cells and left/right flip back here."""
        np.minimum(self.bucket + SWITCH_REFILL, 1.0, out=self.bucket)
        emptiness = np.zeros(MAX_BATTALIONS, dtype=np.float32)
        leaders = [i for i in range(info.battalion_count) if mask[i]]
        if leaders and self.stance_age >= STANCE_LOCK_STEPS and int(actions["stance"][leaders[0]]) != self.stance:
            self.stance = int(actions["stance"][leaders[0]])
            self.stance_age = 0
        if leaders:
            self.formation.steer(self.knobs.choose(actions, leaders[0], mirror))
        if "drill" in actions:
            for i in leaders:
                self.drill[i] = drill_mode(int(actions["drill"][i]))
                mission = int(actions["mission"][i])
                if mirror and mission in (MISSION_LOW, MISSION_HIGH):
                    mission = MISSION_HIGH if mission == MISSION_LOW else MISSION_LOW
                self.mission[i] = mission
        for i in range(info.battalion_count):
            kind = int(actions["type"][i])
            if not mask[i] or kind == ACTION_KEEP or self.age[i] < self.lock[i]:
                continue
            approach = int(actions["approach"][i])
            if mirror and approach in (APPROACH_LEFT, APPROACH_RIGHT):
                approach = APPROACH_RIGHT if approach == APPROACH_LEFT else APPROACH_LEFT
            dest_x, dest_y = self.dest_x[i], self.dest_y[i]
            if kind == ACTION_MOVE:
                cell = int(actions["dest"][i])
                u = ((cell % DEST_GRID_X) + 0.5) / DEST_GRID_X
                v = ((cell // DEST_GRID_X) + 0.5) / DEST_GRID_Y
                dest_x = info.left + u * info.width
                if mirror:
                    dest_x = info.left + info.right - dest_x
                dest_y = info.top + v * info.height
            if self._is_same_order(i, kind, actions, approach, dest_x, dest_y):
                self.pace[i] = int(actions["pace"][i])
                continue
            detached = self.kind[i] in FORMATION_KINDS and kind not in FREE_DETACH_KINDS
            self.kind[i] = kind
            self.pace[i] = int(actions["pace"][i])
            self.target[i] = int(actions["target"][i])
            self.friend[i] = int(actions["screen"][i])
            self.approach[i] = approach
            self.dest_x[i] = dest_x
            self.dest_y[i] = dest_y
            self.age[i] = 0
            self.lock[i] = ATTACK_LOCK_STEPS if kind == ACTION_ATTACK else MIN_ORDER_STEPS
            self.formation_target[i] = -1
            self.committed[i] = False
            self.route_age[i] = ROUTE_REPLAN_STEPS
            self.bucket[i] = max(self.bucket[i] - SWITCH_DRAIN, 0.0)
            emptiness[i] = 1.0 - self.bucket[i] + DETACH_PRICE * detached
        return emptiness

    def _is_same_order(self, i, kind, actions, approach, dest_x, dest_y):
        if kind != self.kind[i]:
            return False
        if kind == ACTION_ATTACK:
            return int(actions["target"][i]) == self.target[i] and approach == self.approach[i]
        if kind == ACTION_SCREEN:
            return int(actions["screen"][i]) == self.friend[i]
        if kind == ACTION_MOVE:
            return dest_x == self.dest_x[i] and dest_y == self.dest_y[i]
        return True

    def features(self, count):
        """What each battalion is currently doing, for the observation; KEEP only makes sense with it."""
        out = np.zeros((MAX_BATTALIONS, ORDER_FEATURE_DIM), dtype=np.float32)
        rows = np.arange(count)
        out[rows, self.kind[:count]] = 1.0
        out[rows, ACTION_COUNT + self.approach[:count]] = (self.kind[:count] == ACTION_ATTACK)
        out[rows, ACTION_COUNT + APPROACH_COUNT] = np.minimum(self.age[:count] / 240.0, 1.0)
        out[rows, ACTION_COUNT + APPROACH_COUNT + 1] = self.committed[:count]
        out[rows, ACTION_COUNT + APPROACH_COUNT + 2] = self.bucket[:count]
        out[rows, ACTION_COUNT + APPROACH_COUNT + 3] = self.age[:count] < self.lock[:count]
        out[rows, ACTION_COUNT + APPROACH_COUNT + 4 + self.stance] = 1.0
        return out

    def step(self, views, own, opponent, info):
        count = info.battalion_count
        x_array, y_array = finite_positions(own, info)
        ex_array, ey_array = finite_positions(opponent, info)
        present_array = present_of(own, count)
        x, y = x_array.tolist(), y_array.tolist()
        ex, ey = ex_array.tolist(), ey_array.tolist()
        present = present_array.tolist()
        enemy_present_array = present_of(opponent, count)
        enemies = [j for j in range(count) if enemy_present_array[j]]
        enemy_present = set(enemies)
        half_width, half_depth = (values.tolist() for values in footprint(own)[:2])
        enemy_half_width, enemy_half_depth = (values.tolist() for values in footprint(opponent)[:2])
        fx, fy = (values.tolist() for values in facing_vectors(own["facing"]))
        lead = [GENERAL_LEAD + depth for depth in half_depth]
        kinds = self.kind.tolist()
        self.age[:count][present_array[:count]] += 1
        self.stance_age += 1
        self.knobs.tick()
        self.rotation.tick()
        enemy_routing = (opponent["lifecycle_state"][:count].astype(np.int64) == ROUTING_LIFECYCLE).tolist()
        standing = [j for j in enemies if not enemy_routing[j]] or enemies
        own_radius, enemy_radius = footprint(own)[2].tolist(), footprint(opponent)[2].tolist()
        engaged = melee_contact(own, opponent, info, count)[:count].tolist()
        reach_of = own["range"][:count].tolist()
        ranged = (own["is_ranged"][:count] > 0.5).tolist()
        routed = ((own["battalion_type"][:count].astype(np.int64) == TYPE_CAVALRY) & (own["is_ranged"][:count] < 0.5)).tolist()
        if any(routed):
            bounds = (info.left, info.top, info.width, info.height)
            if self.router is None or self.router_bounds != bounds:
                self.router = Router(*bounds)
                self.router_bounds = bounds
            obstacles = Obstacles(own, opponent, info).around
        self.cavalry.screened = self.screen.screened() if enabled("cavalry_screen") and enabled("screen_frees_cavalry") and self.screen.active else set()
        cavalry_orders = self.cavalry.orders(own, opponent, info, self.router, {i: int(self.target[i]) for i in range(count) if kinds[i] == ACTION_ATTACK and int(self.target[i]) < count}, {i: int(self.mission[i]) for i in range(count)}) if self.cavalry.active and any(routed) else {}

        def route(i, goal_x, goal_y, ox, oy, radius):
            arrived = math.hypot(x[i] - self.route_x[i], y[i] - self.route_y[i]) < ROUTE_ARRIVE
            moved = math.hypot(goal_x - self.route_goal_x[i], goal_y - self.route_goal_y[i]) > ROUTE_GOAL_SHIFT
            if arrived or moved or self.route_age[i] >= ROUTE_REPLAN_STEPS:
                self.route_x[i], self.route_y[i] = self.router.next_waypoint(x[i], y[i], goal_x, goal_y, ox, oy, radius)
                self.route_goal_x[i] = goal_x
                self.route_goal_y[i] = goal_y
                self.route_age[i] = 0
            else:
                self.route_age[i] += 1
            return float(self.route_x[i]), float(self.route_y[i])

        def detour(i, j):
            if not routed[i] or engaged[i]:
                return False
            ox, oy, radius = obstacles(i, j)
            if segment_clear(x[i], y[i], ex[j], ey[j], ox, oy, radius):
                return False
            order_type[i] = ORDER_MOVE
            dest_x[i], dest_y[i] = route(i, ex[j], ey[j], ox, oy, radius)
            return True

        order_type = [ORDER_HOLD] * MAX_BATTALIONS
        pace = [PACE_WALK] * MAX_BATTALIONS
        target = [0] * MAX_BATTALIONS
        dest_x = list(x)
        dest_y = list(y)

        def nearest_enemy(px, py):
            best, best_distance = -1, math.inf
            for j in enemies:
                distance = math.hypot(ex[j] - px, ey[j] - py)
                if distance < best_distance:
                    best, best_distance = j, distance
            return best

        def hold(i, face_x, face_y):
            order_type[i] = ORDER_HOLD
            dest_x[i] = x[i] + face_x * FACE_DISTANCE
            dest_y[i] = y[i] + face_y * FACE_DISTANCE

        def hold_facing_enemy(i):
            j = nearest_enemy(x[i], y[i])
            if j < 0:
                hold(i, fx[i], fy[i])
                return
            hold(i, *_unit(ex[j] - x[i], ey[j] - y[i], fx[i], fy[i]))

        def general_has_arrived(i, general_x, general_y):
            return math.hypot(x[i] + fx[i] * lead[i] - general_x, y[i] + fy[i] * lead[i] - general_y) < ARRIVE_RADIUS

        def take_position(i, slot_x, slot_y, face_x, face_y):
            general_x = slot_x + face_x * lead[i]
            general_y = slot_y + face_y * lead[i]
            if general_has_arrived(i, general_x, general_y) or math.hypot(x[i] - slot_x, y[i] - slot_y) < ARRIVE_RADIUS:
                hold(i, face_x, face_y)
                return
            order_type[i] = ORDER_MOVE
            dest_x[i] = general_x
            dest_y[i] = general_y
            if math.hypot(x[i] - slot_x, y[i] - slot_y) > RUN_TO_SLOT:
                pace[i] = PACE_RUN

        def attack(i, j):
            order_type[i] = ORDER_ATTACK
            target[i] = j
            dest_x[i] = ex[j]
            dest_y[i] = ey[j]

        def nearest_standing(px, py, candidates=None):
            best, best_distance = -1, math.inf
            for j in (standing if candidates is None else candidates):
                distance = math.hypot(ex[j] - px, ey[j] - py) - enemy_radius[j]
                if distance < best_distance:
                    best, best_distance = j, distance
            return best, best_distance

        def in_formation(i, slot):
            mode = int(self.drill[i]) if drilling else DRILL_LINE
            if i in rotating and not ranged[i]:
                self.formation_target[i] = -1
                take_position(i, *slot[:4])
                return
            slot = shifted_slot(slot, mode, ranged[i])
            slot_x, slot_y, face_x, face_y, rank_depth = slot
            if ranged[i]:
                retreat = tactics.archer_fallback(i, engaged[i])
                if retreat is not None:
                    order_type[i] = ORDER_MOVE
                    dest_x[i], dest_y[i] = retreat
                    pace[i] = PACE_RUN
                    return
                j = tactics.archer_target(i, reach_of[i])
                if j >= 0:
                    attack(i, j)
                else:
                    take_position(i, slot_x, slot_y, face_x, face_y)
                return
            if i in blocks:
                j, block_x, block_y, charge = blocks[i]
                self.formation_target[i] = j
                if charge:
                    attack(i, j)
                else:
                    take_position(i, block_x, block_y, *_unit(ex[j] - block_x, ey[j] - block_y))
                pace[i] = PACE_RUN
                return
            if spears[i] and not engaged[i] and not screening:
                j = tactics.spear_target(i, slot_x, slot_y)
                if j >= 0:
                    self.formation_target[i] = j
                    attack(i, j)
                    if math.hypot(ex[j] - x[i], ey[j] - y[i]) < CHARGE_DISTANCE:
                        pace[i] = PACE_RUN
                    return
            if mode == DRILL_FLANK and not engaged[i]:
                j = flank_threat(x[i], y[i], face_x, face_y, own_radius[i], standing, ex, ey, enemy_radius)
                if j >= 0:
                    self.formation_target[i] = j
                    attack(i, j)
                    pace[i] = PACE_RUN
                    return
            role = roles[i]
            reach = RESERVE_REACH if role == ROLE_RESERVE else STANCE_REACH[0] if role == ROLE_WING else STANCE_REACH[STANCE_HOLD if crisis else self.stance] + rank_depth
            reach *= reach_scale(mode)
            j = int(self.formation_target[i])
            if j not in standing or not (engaged[i] or math.hypot(ex[j] - slot_x, ey[j] - slot_y) - enemy_radius[j] - own_radius[i] <= reach * STICKY_REACH):
                j, gap = nearest_standing(slot_x, slot_y)
                j = j if j >= 0 and gap - own_radius[i] < reach else -1
                if role == ROLE_WING:
                    j = wing_target(i, slot_x, slot_y, j)
            leashed = role != ROLE_WING and not engaged[i] and math.hypot(x[i] - slot_x, y[i] - slot_y) > LEASH
            if j < 0 or leashed:
                self.formation_target[i] = -1
                take_position(i, slot_x, slot_y, face_x, face_y)
                return
            self.formation_target[i] = j
            if not detour(i, j):
                attack(i, j)
            if math.hypot(ex[j] - x[i], ey[j] - y[i]) < CHARGE_DISTANCE or role == ROLE_WING:
                pace[i] = PACE_RUN

        def wing_target(i, slot_x, slot_y, fallback):
            rider, rider_gap = nearest_standing(slot_x, slot_y, [k for k in standing if enemy_cavalry[k]])
            if rider >= 0 and rider_gap - own_radius[i] < WING_GUARD:
                return rider
            archer, archer_gap = nearest_standing(x[i], y[i], [k for k in standing if enemy_ranged[k]])
            if archer >= 0 and archer_gap - own_radius[i] < WING_HUNT:
                return archer
            return fallback

        enemy_ranged = (opponent["is_ranged"][:count] > 0.5).tolist()
        enemy_cavalry = ((opponent["battalion_type"][:count].astype(np.int64) == TYPE_CAVALRY) & (opponent["is_ranged"][:count] < 0.5)).tolist()
        controllable = (own["is_controllable"][:count] > 0.5).tolist()
        doctrine = doctrine_of(self.knobs.current)
        tactics = Tactics(own, opponent, info, doctrine["archers"])
        spears = (own["is_anti_large"][:count] > 0.5).tolist()
        steady = (own["lifecycle_state"][:count].astype(np.int64) != ROUTING_LIFECYCLE).tolist()
        candidates = [i for i in range(count) if present[i] and controllable[i] and steady[i] and not ranged[i] and not routed[i] and kinds[i] in (ACTION_FORM_LINE, ACTION_ADVANCE)]
        for i in candidates:
            if self.drill[i] == DRILL_ROTATE and engaged[i]:
                relief = self.rotation.swap(i, self.reserves.held, x, y)
                if relief is not None:
                    self.reserves.rotate(i, relief)
                elif enabled("rotate_line"):
                    self.rotation.request(i)
        rotating = self.rotation.rotating()
        held = self.reserves.plan(doctrine["reserve"], candidates, own, opponent, info, rotating)
        roles = {i: role_of(own, i, kinds[i] == ACTION_ADVANCE or i in held) for i in range(count) if present[i] and controllable[i] and kinds[i] in (ACTION_FORM_LINE, ACTION_ADVANCE)}
        crisis = self.cohesion.update(own, opponent, info)
        knobs = self.formation.knobs
        if crisis:
            self.formation.knobs = CRISIS_KNOBS
        line = self.formation.slots(roles, own, opponent, info, self.stance)
        line = arrange(line, roles, spears, engaged, half_width, half_depth, doctrine["lineup"], doctrine["archer_post"])
        line = self.rotation.exchange(line, [k for k in candidates if not engaged[k] and k not in held], x, y)
        rotating = self.rotation.rotating()
        self.formation.knobs = knobs
        self.line = line
        drilling = not enabled("drill_after_contact") or any(engaged[k] for k in range(count) if present[k])
        screening = enabled("cavalry_screen") and self.screen.active
        blocks = self.screen.plan(own, opponent, info, [i for i in candidates if i in line and not engaged[i] and i not in rotating], line, cavalry_orders) if screening else {}

        for i in range(count):
            if not present[i]:
                continue
            pace[i] = PACE_CHOICES[self.pace[i]]
            kind = kinds[i]
            if i in cavalry_orders:
                order_type[i], pace[i], target[i], dest_x[i], dest_y[i] = cavalry_orders[i]
                continue

            if kind == ACTION_MOVE:
                if general_has_arrived(i, float(self.dest_x[i]), float(self.dest_y[i])):
                    self.kind[i] = ACTION_FORM_LINE
                    hold_facing_enemy(i)
                else:
                    order_type[i] = ORDER_MOVE
                    dest_x[i] = float(self.dest_x[i])
                    dest_y[i] = float(self.dest_y[i])
                    if routed[i]:
                        dest_x[i], dest_y[i] = route(i, dest_x[i], dest_y[i], *obstacles(i))

            elif kind == ACTION_ATTACK:
                j = int(self.target[i])
                if j >= count or j not in enemy_present:
                    self.kind[i] = ACTION_FORM_LINE
                    self.lock[i] = 0
                    hold_facing_enemy(i)
                    continue
                if enemy_routing[j]:
                    self.lock[i] = 0
                if routed[i] and not self.committed[i] and self.stuck.stuck(i, x[i], y[i]):
                    self.committed[i] = True
                if not self.committed[i] and not ranged[i] and not (routed[i] and enemy_cavalry[j]) and self._flank_waypoint(i, j, x, y, ex, ey, float(opponent["facing"][j]), enemy_half_width, enemy_half_depth, half_depth, order_type, dest_x, dest_y):
                    if routed[i]:
                        dest_x[i], dest_y[i] = route(i, dest_x[i], dest_y[i], *obstacles(i, j, keep_target=True))
                    continue
                if not self.committed[i] and self.age[i] <= FLANK_GIVE_UP_STEPS and detour(i, j):
                    continue
                self.committed[i] = True
                attack(i, j)

            elif kind in (ACTION_FORM_LINE, ACTION_ADVANCE) and i in line:
                in_formation(i, line[i])

            elif kind == ACTION_SCREEN:
                j = int(self.friend[i])
                if j == i or j >= count or not present[j]:
                    self.kind[i] = ACTION_FORM_LINE
                    hold_facing_enemy(i)
                    continue
                threat = nearest_enemy(x[j], y[j])
                if threat < 0:
                    hold(i, fx[i], fy[i])
                    continue
                if math.hypot(ex[threat] - x[i], ey[threat] - y[i]) < SCREEN_INTERCEPT + half_depth[i] + enemy_half_depth[threat]:
                    attack(i, threat)
                    continue
                face_x, face_y = _unit(ex[threat] - x[j], ey[threat] - y[j])
                gap = half_depth[j] + half_depth[i] + SCREEN_GAP
                take_position(i, x[j] + face_x * gap, y[j] + face_y * gap, face_x, face_y)

            else:
                hold_facing_enemy(i)

        views["type"][:] = order_type
        views["pace"][:] = pace
        views["target"][:] = target
        views["dest_x"][:] = dest_x
        views["dest_y"][:] = dest_y

    def _flank_waypoint(self, i, j, x, y, ex, ey, facing, enemy_half_width, enemy_half_depth, own_half_depth, order_type, dest_x, dest_y):
        """Steers i round to the requested side of j; returns False once it is there and should charge."""
        approach = int(self.approach[i])
        if approach == APPROACH_FRONT or self.age[i] > FLANK_GIVE_UP_STEPS:
            return False
        tfx, tfy = math.cos(facing * QUARTER), math.sin(facing * QUARTER)
        tlx, tly = tfy, -tfx
        # same sectors as geometry.sector and flank.c, for one point
        dx = x[i] - ex[j]
        dy = y[i] - ey[j]
        along = (dx * tfx + dy * tfy) / max(enemy_half_depth[j], 1e-6)
        across = (dx * tlx + dy * tly) / max(enemy_half_width[j], 1e-6)
        length = math.sqrt(along * along + across * across)
        cos = along / max(length, 1e-6) if length > 1e-6 else 1.0
        side = (across > 0) - (across < 0)
        wanted_side = 1.0 if approach == APPROACH_LEFT else -1.0
        if approach == APPROACH_REAR and cos <= REAR_COS:
            return False
        if approach != APPROACH_REAR and FRONT_COS > cos > REAR_COS and side == wanted_side:
            return False

        if approach == APPROACH_REAR:
            wanted_side = side if side != 0 else 1.0
        side_reach = enemy_half_width[j] + own_half_depth[i] + FLANK_MARGIN
        rear_reach = enemy_half_depth[j] + own_half_depth[i] + FLANK_MARGIN
        if approach == APPROACH_REAR and cos < FRONT_COS:
            wx = ex[j] - tfx * rear_reach
            wy = ey[j] - tfy * rear_reach
        elif approach == APPROACH_REAR:
            wx = ex[j] + tlx * wanted_side * side_reach - tfx * rear_reach
            wy = ey[j] + tly * wanted_side * side_reach - tfy * rear_reach
        else:
            wx = ex[j] + tlx * wanted_side * side_reach
            wy = ey[j] + tly * wanted_side * side_reach
        order_type[i] = ORDER_MOVE
        dest_x[i] = wx
        dest_y[i] = wy
        return True
