import math

STUCK_STEPS = 6
STUCK_MOVE = 20.0


class StuckWatch:

    def __init__(self):
        self.anchor = {}
        self.still = {}

    def stuck(self, i, x, y):
        ax, ay = self.anchor.setdefault(i, (x, y))
        if math.hypot(x - ax, y - ay) > STUCK_MOVE:
            self.anchor[i] = (x, y)
            self.still[i] = 0
            return False
        self.still[i] = self.still.get(i, 0) + 1
        if self.still[i] < STUCK_STEPS:
            return False
        self.anchor[i] = (x, y)
        self.still[i] = 0
        return True
