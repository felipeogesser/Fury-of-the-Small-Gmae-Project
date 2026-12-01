import os

import numpy as np

from runners import OpponentPool

PRIOR_GAMES = 2.0
HARDNESS_POWER = 2.0
FLOOR = 0.05


class PrioritizedPool(OpponentPool):

    def __init__(self, directory, cfg, size):
        self.record_book = {}
        self.current = None
        super().__init__(directory, cfg, size)

    def weights(self):
        names = [os.path.basename(path) for path, _ in self.snapshots]
        rates = []
        for name in names:
            wins, games = self.record_book.get(name, (0.0, 0.0))
            rates.append((wins + PRIOR_GAMES / 2.0) / (games + PRIOR_GAMES))
        hardness = np.maximum((1.0 - np.array(rates)) ** HARDNESS_POWER, FLOOR)
        return names, hardness / hardness.sum()

    def sample(self, rng):
        names, weights = self.weights()
        index = rng.choices(range(len(self.snapshots)), weights=weights.tolist())[0]
        path, state = self.snapshots[index]
        self.model.load_state_dict(state)
        self.current = names[index]
        return self.current

    def record(self, outcome):
        if self.current is None:
            return
        wins, games = self.record_book.get(self.current, (0.0, 0.0))
        score = 1.0 if outcome == "win" else 0.5 if outcome == "draw" else 0.0
        self.record_book[self.current] = (wins + score, games + 1.0)
        self.current = None
