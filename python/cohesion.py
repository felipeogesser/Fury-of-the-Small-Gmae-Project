import numpy as np

from config import ROUTING_LIFECYCLE
from features import enabled
from flex_formation import HOLD, REFUSE
from geometry import present_of

ENTER_RATIO = 0.75
EXIT_RATIO = 0.9
CRISIS_KNOBS = {"sectors": [REFUSE, HOLD, REFUSE], "loose": False}


def _strength(snapshot, count):
    standing = present_of(snapshot, count)[:count] & (snapshot["lifecycle_state"][:count].astype(np.int64) != ROUTING_LIFECYCLE)
    return float(np.clip(snapshot["hp"][:count], 0.0, None)[standing].sum())


class Cohesion:

    def __init__(self):
        self.crisis = False
        self.active = enabled("cohesion")

    def update(self, own, opponent, info):
        if not self.active:
            return False
        count = info.battalion_count
        ratio = _strength(own, count) / max(_strength(opponent, count), 1.0)
        if self.crisis and ratio > EXIT_RATIO:
            self.crisis = False
        elif not self.crisis and ratio < ENTER_RATIO:
            self.crisis = True
        return self.crisis
