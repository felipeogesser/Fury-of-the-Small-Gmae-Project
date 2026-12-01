import torch
import torch.nn as nn

from cavalry_brain import MISSION_AUTO, MISSION_COUNT
from drill import DRILL_COUNT, DRILL_LINE

UNIT_COMMAND_SIZES = {"drill": DRILL_COUNT, "mission": MISSION_COUNT}
UNIT_COMMAND_DEFAULTS = {"drill": DRILL_LINE, "mission": MISSION_AUTO}
UNIT_COMMAND_KEYS = tuple(UNIT_COMMAND_SIZES)
DEFAULT_BIAS = 3.0


class UnitCommands(nn.Module):

    def __init__(self, hidden):
        super().__init__()
        self.layers = nn.ModuleDict({key: nn.Linear(hidden, size) for key, size in UNIT_COMMAND_SIZES.items()})
        for key, layer in self.layers.items():
            nn.init.normal_(layer.weight, std=0.01)
            nn.init.zeros_(layer.bias)
            with torch.no_grad():
                layer.bias[UNIT_COMMAND_DEFAULTS[key]] = DEFAULT_BIAS

    def forward(self, unit):
        return {key: layer(unit) for key, layer in self.layers.items()}
