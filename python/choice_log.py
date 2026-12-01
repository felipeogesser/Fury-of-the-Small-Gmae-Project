import json
import os
from collections import Counter

from doctrine import doctrine_of


class ChoiceLog:

    def __init__(self, path):
        self.path = path
        self.counts = {}

    def record(self, book, observation):
        rows = observation["cmask"].nonzero()[0]
        lmask, bmask = observation["lmask"], observation["bmask"]
        for i in rows:
            if lmask[i]:
                self._add("drill", int(book.drill[i]))
            elif bmask[i]:
                self._add("mission", int(book.mission[i]))
        self._add("stance", int(book.stance))
        for key, value in doctrine_of(book.knobs.current).items():
            self._add(key, int(value))

    def _add(self, key, value):
        self.counts.setdefault(key, Counter())[value] += 1

    def save(self):
        with open(self.path, "w") as handle:
            json.dump({key: dict(sorted(counter.items())) for key, counter in self.counts.items()}, handle)


def choice_log_from_environment():
    path = os.environ.get("CGAME_CHOICES")
    return ChoiceLog(path) if path else None
