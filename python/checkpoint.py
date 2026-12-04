import os

import torch


def save_checkpoint(path, payload):
    directory = os.path.dirname(path)
    if directory:
        os.makedirs(directory, exist_ok=True)
    temporary = path + ".tmp"
    torch.save(payload, temporary)
    os.replace(temporary, path)


GROWABLE_DIMS = ("entity", "enemy_pair", "friend_pair", "global")


def load_checkpoint(path, model=None):
    payload = torch.load(path, map_location="cpu")
    if model is not None:
        _grow_inputs(payload, model)
    return payload


def _grow_inputs(payload, model):
    saved = dict(payload.get("dims", {}))
    current = dict(model.dims)
    if set(saved) != set(current):
        return
    if any(saved[key] != value for key, value in current.items() if key not in GROWABLE_DIMS):
        return
    if any(saved[key] > current[key] for key in GROWABLE_DIMS):
        return
    fresh = model.state_dict()
    saved_model = payload["model"]
    if saved == current and set(saved_model) == set(fresh):
        return
    payload["model"] = {name: _widen(saved_model[name], tensor.shape) if name in saved_model else tensor.clone() for name, tensor in fresh.items()}
    optimizer = payload.get("optimizer")
    if optimizer:
        parameter_shapes = [parameter.shape for parameter in model.parameters()]
        optimizer["param_groups"][0]["params"] = list(range(len(parameter_shapes)))
        for index, state in optimizer["state"].items():
            for key in ("exp_avg", "exp_avg_sq"):
                if key in state:
                    state[key] = _widen(state[key], parameter_shapes[index])
    payload["dims"] = current


def _widen(tensor, shape):
    if tensor.shape == shape:
        return tensor
    grown = tensor.new_zeros(shape)
    grown[tuple(slice(0, size) for size in tensor.shape)] = tensor
    return grown