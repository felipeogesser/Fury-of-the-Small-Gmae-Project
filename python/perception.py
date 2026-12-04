import numpy as np

from config import MAX_BATTALIONS, ROUTING_LIFECYCLE, TYPE_CAVALRY
from doctrine import ARCHER_CHOICES, RESERVE_CHOICES, doctrine_of
from geometry import contact_matrix, finite_positions, footprint, present_of

MORALE_BITS = 11
MORALE_STATES = 5.0
MOTION_SCALE = 15.0
MOTION_CLIP = 3.0
GAP_SCALE = 1000.0
GAP_NONE = 2.0
COUNT_SCALE = 3.0
ARMY_SCALE = 10.0
CONTACT_HORIZON = 40.0
ENTITY_EXTRA_DIM = 3 + MORALE_BITS + 4 + 2
PAIR_EXTRA_DIM = 4
GLOBAL_EXTRA_DIM = 7 + RESERVE_CHOICES + ARCHER_CHOICES
INDICES = np.arange(MAX_BATTALIONS)


class Motion:

    def __init__(self):
        self.step = None
        self.positions = None
        self.velocity = [np.zeros((2, MAX_BATTALIONS)), np.zeros((2, MAX_BATTALIONS))]

    def update(self, snapshots, info, step):
        if step == self.step:
            return self.velocity
        positions = [np.stack(finite_positions(snapshot, info)) for snapshot in snapshots]
        if self.positions is not None and step > self.step:
            elapsed = float(step - self.step)
            for army in (0, 1):
                moved = (positions[army] - self.positions[army]) / elapsed
                present = present_of(snapshots[army], info.battalion_count)
                self.velocity[army] = np.where(present[None, :], moved, 0.0)
        self.positions = positions
        self.step = step
        return self.velocity


def _standing(snapshot, count):
    return present_of(snapshot, count) & (snapshot["lifecycle_state"].astype(np.int64) != ROUTING_LIFECYCLE)


def _kinds(snapshot):
    ranged = snapshot["is_ranged"] > 0.5
    cavalry = (snapshot["battalion_type"].astype(np.int64) == TYPE_CAVALRY) & ~ranged
    return ranged, cavalry


def _morale_bits(snapshot):
    flags = snapshot["morale_modifiers"].astype(np.int64)
    return ((flags[:, None] >> np.arange(MORALE_BITS)[None, :]) & 1).astype(np.float32)


def _gaps(own, enemy, info):
    x, y = finite_positions(own, info)
    ex, ey = finite_positions(enemy, info)
    distance = np.hypot(ex[None, :] - x[:, None], ey[None, :] - y[:, None])
    return distance - footprint(own)[2][:, None] - footprint(enemy)[2][None, :], distance


def _entity_extra(own, enemy, velocity, info, mirror, book):
    count = info.battalion_count
    vx, vy = velocity
    if mirror:
        vx = -vx
    vx = np.clip(vx / MOTION_SCALE, -MOTION_CLIP, MOTION_CLIP)
    vy = np.clip(vy / MOTION_SCALE, -MOTION_CLIP, MOTION_CLIP)
    speed = np.hypot(vx, vy)
    gap, _ = _gaps(own, enemy, info)
    standing = _standing(enemy, count)
    _, enemy_cavalry = _kinds(enemy)
    contacts = contact_matrix(own, enemy, info, count)
    targeted = (enemy["target_battalion_idx"].astype(np.int64)[None, :] == INDICES[:, None]) & standing[None, :]
    targeted &= enemy["is_controllable"][None, :] > 0.5

    def nearest(mask):
        values = np.where(mask[None, :], gap, np.inf).min(axis=1)
        return np.where(np.isfinite(values), np.clip(values / GAP_SCALE, 0.0, GAP_NONE), GAP_NONE)

    reserve = np.zeros(MAX_BATTALIONS)
    released = np.zeros(MAX_BATTALIONS)
    if book is not None:
        reserve[list(book.reserves.held)] = 1.0
        released[list(book.reserves.released)] = 1.0
    extra = np.concatenate([
        np.stack([vx, vy, speed], axis=1),
        _morale_bits(own),
        np.stack([
            np.minimum(contacts.sum(axis=1) / COUNT_SCALE, 1.0),
            np.minimum(targeted.sum(axis=1) / COUNT_SCALE, 1.0),
            nearest(standing & enemy_cavalry),
            nearest(standing),
            reserve,
            released,
        ], axis=1),
    ], axis=1).astype(np.float32)
    extra[~present_of(own, count)] = 0.0
    return extra


def _pair_extra(own, enemy, velocities, info, side):
    count = info.battalion_count
    gap, distance = _gaps(own, enemy, info)
    x, y = finite_positions(own, info)
    ex, ey = finite_positions(enemy, info)
    ux = (ex[None, :] - x[:, None]) / np.maximum(distance, 1e-6)
    uy = (ey[None, :] - y[:, None]) / np.maximum(distance, 1e-6)
    own_v, enemy_v = velocities[side], velocities[1 - side]
    closing = (own_v[0][:, None] - enemy_v[0][None, :]) * ux + (own_v[1][:, None] - enemy_v[1][None, :]) * uy
    contact_in = np.where(closing > 1e-3, np.maximum(gap, 0.0) / np.maximum(closing, 1e-3), np.inf)
    own_ranged, own_cavalry = _kinds(own)
    infantry = present_of(own, count) & ~own_ranged & ~own_cavalry
    pinned = (contact_matrix(own, enemy, info, count) & infantry[:, None]).any(axis=0)
    wavering = np.clip(enemy["morale_state"].astype(np.float64) / MORALE_STATES, 0.0, 1.0)
    pair = np.stack([
        np.clip(closing / MOTION_SCALE, -MOTION_CLIP, MOTION_CLIP),
        np.minimum(contact_in / CONTACT_HORIZON, 1.0),
        np.broadcast_to(pinned[None, :], gap.shape).astype(np.float64),
        np.broadcast_to(wavering[None, :], gap.shape),
    ], axis=-1).astype(np.float32)
    mask = present_of(own, count)[:, None] & present_of(enemy, count)[None, :]
    pair[~mask] = 0.0
    return pair


def _global_extra(own, enemy, info, book):
    count = info.battalion_count

    def morale(snapshot):
        present = present_of(snapshot, count)
        if not present.any():
            return 0.0
        return float(np.clip(snapshot["morale_state"][present] / MORALE_STATES, 0.0, 1.0).mean())

    own_ranged, own_cavalry = _kinds(own)
    enemy_ranged, enemy_cavalry = _kinds(enemy)
    own_standing = _standing(own, count)
    enemy_standing = _standing(enemy, count)
    doctrine = doctrine_of(book.knobs.current if book is not None else None)
    reserve = np.zeros(RESERVE_CHOICES)
    reserve[doctrine["reserve"]] = 1.0
    archers = np.zeros(ARCHER_CHOICES)
    archers[doctrine["archers"]] = 1.0
    held = len(book.reserves.held) if book is not None else 0
    return np.concatenate([
        [
            morale(own),
            morale(enemy),
            (own_standing & own_cavalry).sum() / ARMY_SCALE,
            (enemy_standing & enemy_cavalry).sum() / ARMY_SCALE,
            (own_standing & own_ranged).sum() / ARMY_SCALE,
            (enemy_standing & enemy_ranged).sum() / ARMY_SCALE,
            held / COUNT_SCALE,
        ],
        reserve,
        archers,
    ]).astype(np.float32)


class Perception:

    def __init__(self, info):
        self.info = info
        self.motion = Motion()

    def extend(self, observations, snapshots, books, step):
        velocities = self.motion.update(snapshots, self.info, step)
        for side, observation in enumerate(observations):
            own, enemy = snapshots[side], snapshots[1 - side]
            mirror = side == 1
            observation["friend"] = np.concatenate([observation["friend"], _entity_extra(own, enemy, velocities[side], self.info, mirror, books[side])], axis=1)
            observation["enemy"] = np.concatenate([observation["enemy"], _entity_extra(enemy, own, velocities[1 - side], self.info, mirror, None)], axis=1)
            observation["epair"] = np.concatenate([observation["epair"], _pair_extra(own, enemy, velocities, self.info, side)], axis=-1)
            observation["glob"] = np.concatenate([observation["glob"], _global_extra(own, enemy, self.info, books[side])])
            observation["bmask"] = observation["cmask"] & ~observation["lmask"] & bool(books[side].cavalry.active)
        return observations
