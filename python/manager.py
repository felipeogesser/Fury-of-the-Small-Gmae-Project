import torch
import torch.nn as nn

from flex_formation import HOLD, PUSH, REFUSE
from influence import SECTORS
from arrangement import mirror_post
from doctrine import DOCTRINE_DEFAULTS, DOCTRINE_KEYS, DoctrineHead

SECTOR_CHOICES = (REFUSE, HOLD, PUSH)
SECTOR_KEYS = tuple(f"sector_{k}" for k in range(SECTORS))
MANAGER_KEYS = SECTOR_KEYS + ("loose",) + DOCTRINE_KEYS
DEFAULT_ACTIONS = {**{key: SECTOR_CHOICES.index(PUSH) for key in SECTOR_KEYS}, "loose": 0, **DOCTRINE_DEFAULTS}
KNOB_LOCK_STEPS = 24
PUSH_BIAS = 1.0


class ManagerHead(nn.Module):

    def __init__(self, hidden, extra):
        super().__init__()
        self.sectors = nn.Linear(hidden + extra, SECTORS * len(SECTOR_CHOICES))
        self.loose = nn.Linear(hidden + extra, 2)
        for layer in (self.sectors, self.loose):
            nn.init.normal_(layer.weight, std=0.01)
            nn.init.zeros_(layer.bias)
        with torch.no_grad():
            self.sectors.bias.view(SECTORS, len(SECTOR_CHOICES))[:, SECTOR_CHOICES.index(PUSH)] = PUSH_BIAS
        self.doctrine = DoctrineHead(hidden + extra)

    def forward(self, context, pressure, own_count):
        context = torch.cat([context, pressure], dim=-1)
        sectors = self.sectors(context).view(-1, SECTORS, len(SECTOR_CHOICES))
        logits = {key: sectors[:, k].unsqueeze(1).expand(-1, own_count, -1) for k, key in enumerate(SECTOR_KEYS)}
        logits["loose"] = self.loose(context).unsqueeze(1).expand(-1, own_count, -1)
        logits.update(self.doctrine(context, own_count))
        return logits


class Knobs:

    def __init__(self):
        self.current = None
        self.age = KNOB_LOCK_STEPS

    def tick(self):
        self.age += 1

    def choose(self, actions, index, mirror):
        if self.age < KNOB_LOCK_STEPS:
            return self.current
        sectors = [SECTOR_CHOICES[int(actions[key][index])] for key in SECTOR_KEYS]
        if mirror:
            sectors = sectors[::-1]
        wanted = {"sectors": sectors, "loose": bool(int(actions["loose"][index]))}
        wanted.update({key: int(actions[key][index]) for key in DOCTRINE_KEYS})
        if mirror:
            wanted["archer_post"] = mirror_post(wanted["archer_post"])
        if wanted != self.current:
            self.current = wanted
            self.age = 0
        return self.current


OUTNUMBERED = 1.3
OVERWHELMED = 2.0


def teacher_knobs(pressure):
    enemy, own = pressure[:SECTORS], pressure[SECTORS:]
    sectors = []
    for k in range(SECTORS):
        ratio = enemy[k] / max(own[k], 1e-3)
        edge = k in (0, SECTORS - 1)
        if edge and ratio > OVERWHELMED:
            sectors.append(REFUSE)
        elif ratio > OUTNUMBERED:
            sectors.append(HOLD)
        else:
            sectors.append(PUSH)
    return {"sectors": sectors, "loose": False}


def knob_actions(knobs):
    actions = {key: SECTOR_CHOICES.index(mode) for key, mode in zip(SECTOR_KEYS, knobs["sectors"])}
    actions["loose"] = int(knobs["loose"])
    actions.update({key: int(knobs.get(key, value)) for key, value in DOCTRINE_DEFAULTS.items()})
    return actions


def mirror_sectors(actions):
    flipped = [actions[key].copy() for key in reversed(SECTOR_KEYS)]
    for key, values in zip(SECTOR_KEYS, flipped):
        actions[key] = values
    return actions
