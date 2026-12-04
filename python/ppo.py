import numpy as np
import torch
import torch.nn as nn

from model import ACTION_KEYS, GLOBAL_KEYS, OBS_KEYS, ROW_KEYS, deciding_of, evaluate_actions


class RolloutBuffer:
    """Decision windows of the learning armies; reward, value and advantage are per battalion."""

    def __init__(self):
        self.items = [[], []]
        self.pending = [None, None]

    def add_pending(self, side, transition):
        self.pending[side] = transition

    def finalize(self, side, reward, done):
        transition = self.pending[side]
        if transition is None:
            return
        transition["reward"] = reward
        transition["done"] = done
        self.items[side].append(transition)
        self.pending[side] = None

    def drop_pending(self):
        self.pending = [None, None]

    def size(self):
        return len(self.items[0]) + len(self.items[1])

    def build(self, gamma, lam):
        collected = []
        for side in (0, 1):
            items = self.items[side]
            if not items:
                continue
            bootstrap = self.pending[side]
            advantage = np.zeros_like(items[-1]["value"])
            for t in reversed(range(len(items))):
                following = items[t + 1] if t + 1 < len(items) else bootstrap
                if following is None or items[t]["done"]:
                    next_value = np.zeros_like(advantage)
                    alive = np.zeros_like(advantage)
                else:
                    alive = following["obs"]["fmask"].astype(np.float32)
                    next_value = following["value"] * alive
                delta = items[t]["reward"] + gamma * next_value - items[t]["value"]
                advantage = delta + gamma * lam * alive * advantage
                items[t]["advantage"] = advantage.astype(np.float32)
                items[t]["return"] = (advantage + items[t]["value"]).astype(np.float32)
            collected.extend(items)
        self.items = [[], []]
        if not collected:
            return None
        return _collate(collected)


class DemoBuffer:
    """The teacher bot's decisions, as observation and order pairs in the network's own frame."""

    def __init__(self, size):
        self.size = size
        self.items = []

    def add(self, obs, actions):
        self.items.append(_trim_demo({"obs": obs, "actions": actions}))
        if len(self.items) > self.size:
            self.items.pop(0)

    def __len__(self):
        return len(self.items)

    def state(self):
        return self.items

    def load(self, items):
        self.items = items[-self.size:]

    def sample(self, count, rng, device):
        picks = [self.items[k] for k in rng.integers(0, len(self.items), size=min(count, len(self.items)))]
        width = max(item["obs"]["fmask"].shape[0] for item in picks)
        picks = [_pad_demo(item, width) for item in picks]
        obs = {}
        for key in OBS_KEYS:
            stacked = np.stack([item["obs"][key] for item in picks])
            dtype = torch.bool if stacked.dtype == np.bool_ else torch.float32
            obs[key] = torch.as_tensor(stacked, dtype=dtype, device=device)
        actions = {key: torch.as_tensor(np.stack([item["actions"][key] for item in picks]).astype(np.int64), device=device) for key in ACTION_KEYS}
        return obs, actions


def _trim_demo(item):
    obs = item["obs"]
    present = np.nonzero(obs["fmask"] | obs["emask"])[0]
    count = int(present[-1]) + 1 if present.size else 1
    trimmed = {key: obs[key][:count] for key in ROW_KEYS}
    trimmed.update({key: obs[key][:count, :count] for key in ("epair", "fpair")})
    trimmed.update({key: obs[key] for key in GLOBAL_KEYS})
    return {"obs": trimmed, "actions": {key: value[:count] for key, value in item["actions"].items()}, "size": obs["fmask"].shape[0]}


def _pad_demo(item, size):
    obs = {}
    for key, value in item["obs"].items():
        if key in GLOBAL_KEYS:
            obs[key] = value
            continue
        shape = (size, size) + value.shape[2:] if key in ("epair", "fpair") else (size,) + value.shape[1:]
        padded = np.zeros(shape, dtype=value.dtype)
        padded[tuple(slice(0, n) for n in value.shape)] = value
        obs[key] = padded
    actions = {}
    for key, value in item["actions"].items():
        padded = np.zeros(size, dtype=value.dtype)
        padded[:value.shape[0]] = value
        actions[key] = padded
    return {"obs": obs, "actions": actions}


def imitation_scale(cfg, update_count):
    if update_count < cfg.start:
        return 0.0
    progress = min((update_count - cfg.start) / max(cfg.anneal_updates, 1), 1.0)
    return cfg.coef + (cfg.floor - cfg.coef) * progress


PAIR_KEYS = ("epair", "fpair")


def _collate(items):
    batch = {}
    for key in OBS_KEYS:
        batch[key] = np.stack([item["obs"][key] for item in items])
    for key in ACTION_KEYS:
        batch[key] = np.stack([item["actions"][key] for item in items]).astype(np.int64)
    for key in ("log_prob", "value", "advantage", "return"):
        batch[key] = np.stack([item[key] for item in items]).astype(np.float32)
    present = np.nonzero((batch["fmask"] | batch["emask"]).any(axis=0))[0]
    count = int(present[-1]) + 1 if present.size else 1
    return {key: value if key in GLOBAL_KEYS else value[:, :count, :count] if key in PAIR_KEYS else value[:, :count] for key, value in batch.items()}


def pad_batch(batch, size):
    width = batch["fmask"].shape[1]
    if width == size:
        return batch
    padded = {}
    for key, value in batch.items():
        if key in GLOBAL_KEYS:
            padded[key] = value
            continue
        shape = list(value.shape)
        shape[1] = size
        if key in PAIR_KEYS:
            shape[2] = size
        out = np.zeros(shape, dtype=value.dtype)
        out[tuple(slice(0, n) for n in value.shape)] = value
        padded[key] = out
    return padded


def merge_batches(parts):
    size = max(part["fmask"].shape[1] for part in parts)
    parts = [pad_batch(part, size) for part in parts]
    return {key: np.concatenate([part[key] for part in parts]) for key in parts[0]}


def adapt_entropy_coef(cfg, coef, entropy):
    coef *= float(np.exp(cfg.entropy_rate * (cfg.entropy_target - entropy)))
    return min(max(coef, cfg.entropy_coef_min), cfg.entropy_coef_max)


def ppo_update(model, optimizer, batch, cfg, device, demos=None, imitation=0.0, entropy_coef=None):
    if entropy_coef is None:
        entropy_coef = cfg.entropy_coef
    count = batch["value"].shape[0]
    cmask = batch["cmask"]
    leader = cmask & (np.cumsum(cmask, axis=-1) == 1)
    control = cmask
    advantage = batch["advantage"]
    if control.sum() > 1:
        mean = advantage[control].mean()
        std = advantage[control].std()
        advantage = (advantage - mean) / (std + 1e-8)
    present = batch["fmask"]
    team = (advantage * present).sum(axis=-1) / np.maximum(present.sum(axis=-1), 1)
    advantage = np.where(leader, team[:, None], advantage)
    tensors = {}
    for key in OBS_KEYS:
        dtype = torch.bool if batch[key].dtype == np.bool_ else torch.float32
        tensors[key] = torch.as_tensor(batch[key], dtype=dtype, device=device)
    for key in ACTION_KEYS:
        tensors[key] = torch.as_tensor(batch[key], dtype=torch.int64, device=device)
    old_log_prob = torch.as_tensor(batch["log_prob"], device=device)
    advantage_tensor = torch.as_tensor(advantage, dtype=torch.float32, device=device)
    returns = torch.as_tensor(batch["return"], device=device)
    totals = {"policy_loss": 0.0, "value_loss": 0.0, "entropy": 0.0, "approx_kl": 0.0, "imitation": 0.0}
    rng = np.random.default_rng()
    imitating = demos is not None and len(demos) > 0 and imitation > 0.0
    batches = 0
    stopped = False
    for _ in range(cfg.epochs):
        permutation = torch.randperm(count, device=device)
        for start in range(0, count, cfg.minibatch_size):
            index = permutation[start:start + cfg.minibatch_size]
            obs = {key: tensors[key][index] for key in OBS_KEYS}
            actions = {key: tensors[key][index] for key in ACTION_KEYS}
            log_prob, entropy, value = evaluate_actions(model, obs, actions)
            mask = deciding_of(obs["cmask"], obs["lmask"]).float()
            denominator = mask.sum().clamp(min=1.0)
            ratio = torch.exp((log_prob - old_log_prob[index]) * mask)
            with torch.no_grad():
                approx_kl = (((ratio - 1.0) - torch.log(ratio)) * mask).sum() / denominator
            if batches > 0 and cfg.target_kl > 0.0 and approx_kl.item() > 1.5 * cfg.target_kl:
                stopped = True
                break
            minibatch_advantage = advantage_tensor[index]
            surrogate = torch.min(ratio * minibatch_advantage, torch.clamp(ratio, 1.0 - cfg.clip, 1.0 + cfg.clip) * minibatch_advantage)
            policy_loss = -(surrogate * mask).sum() / denominator
            entropy_mean = (entropy * mask).sum() / denominator
            value_mask = obs["fmask"].float()
            value_loss = (((value - returns[index]) ** 2) * value_mask).sum() / value_mask.sum().clamp(min=1.0)
            loss = policy_loss + cfg.value_coef * value_loss - entropy_coef * entropy_mean
            if imitating:
                demo_obs, demo_actions = demos.sample(cfg.imitation.minibatch_size, rng, device)
                demo_log_prob, _, _ = evaluate_actions(model, demo_obs, demo_actions)
                demo_mask = deciding_of(demo_obs["cmask"], demo_obs["lmask"]).float()
                imitation_loss = -(demo_log_prob * demo_mask).sum() / demo_mask.sum().clamp(min=1.0)
                loss = loss + imitation * imitation_loss
                totals["imitation"] += imitation_loss.item()
            optimizer.zero_grad()
            loss.backward()
            nn.utils.clip_grad_norm_(model.parameters(), cfg.max_grad_norm)
            optimizer.step()
            totals["policy_loss"] += policy_loss.item()
            totals["value_loss"] += value_loss.item()
            totals["entropy"] += entropy_mean.item()
            totals["approx_kl"] += approx_kl.item()
            batches += 1
        if stopped:
            break
    stats = {key: value / max(batches, 1) for key, value in totals.items()}
    stats["epochs"] = batches / -(-count // cfg.minibatch_size)
    return stats
