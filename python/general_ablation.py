import os

import torch

VALID_FLOOR = -1e8
FORCED = 1e6


class ReplacedGeneral(torch.nn.Module):

    def __init__(self, network, mode, forced=None):
        super().__init__()
        self.network = network
        self.mode = mode
        self.forced = forced or {}
        self.stance_free = network.stance_free

    def forward(self, *inputs):
        logits, value = self.network(*inputs)
        return {key: self._replace(key, values) for key, values in logits.items()}, value

    def _replace(self, key, values):
        if key in self.forced:
            values = values.clone()
            values[..., self.forced[key]] = FORCED
            return values
        if self.mode == "network":
            return values
        valid = values > VALID_FLOOR
        choice = torch.rand_like(values) if self.mode == "random" else torch.zeros_like(values)
        return torch.where(valid, choice, values)


def _forced():
    pairs = [item.split("=") for item in os.environ.get("CGAME_FORCE", "").split(",") if "=" in item]
    return {key.strip(): int(value) for key, value in pairs}


def general_from_environment(network):
    mode = os.environ.get("CGAME_GENERAL", "network")
    forced = _forced()
    if mode == "network" and not forced:
        return network
    return ReplacedGeneral(network, mode, forced).eval()
