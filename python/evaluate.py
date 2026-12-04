import glob
import os

import numpy as np

from battle_trace import BattleTrace
from bots import BOTS
from checkpoint import load_checkpoint
from general_ablation import general_from_environment
from choice_log import choice_log_from_environment
from model import select_actions
from observation import RAW_FIELDS, RunningNorm
from rewards import RewardTracker
from runners import Battle, build_model, control_mask, outcome_for, read_snapshots
from shm_layout import EpisodeResult

EVAL_HEADER = "update,opponent,battles,wins,losses,draws,win_rate,seconds,crowding,switching,matchup,line,flank,cavalry_archers,cavalry_hunting,cavalry_frontal\n"
EXTRA_COLUMNS = ("line", "flank", "cavalry_archers", "cavalry_hunting", "cavalry_frontal")


def load_network(cfg, path):
    model = build_model(cfg)
    payload = load_checkpoint(path, model)
    model.load_state_dict(payload["model"])
    model.eval()
    normalizer = RunningNorm(len(RAW_FIELDS))
    normalizer.load_state_dict(payload["normalizer"])
    return model, normalizer


class Scripted:

    def __init__(self, bot):
        self.name = bot.name
        self.kind = type(bot)

    def fresh(self):
        self.bot = self.kind()
        return self

    def command(self, battle, snapshots, observations, side):
        battle.books[side].mark_scripted()
        actions = self.bot.act(snapshots[side], snapshots[1 - side], battle.info)
        battle.apply(side, actions, control_mask(observations[side]), False)


class Rival:

    def __init__(self, cfg, path):
        self.name = os.path.splitext(os.path.basename(path))[0]
        self.model, self.normalizer = load_network(cfg, path)

    def fresh(self):
        return self

    def command(self, battle, snapshots, observations, side):
        own = battle.observe(snapshots, self.normalizer, False)[side]
        actions, _, _ = select_actions(self.model, [own], True)
        battle.apply(side, actions[0], control_mask(observations[side]), side == 1)


class Evaluator:

    def __init__(self, cfg, snapshot_path, log_path, update):
        self.model, self.normalizer = load_network(cfg, snapshot_path)
        self.model = general_from_environment(self.model)
        self.cfg = cfg
        self.log_path = log_path
        self.update = update
        names = cfg.evaluation.opponents or [bot.name for bot in BOTS]
        self.opponents = [Scripted(next(bot for bot in BOTS if bot.name == name)) for name in names]
        rivals = sorted(glob.glob(os.path.join(os.path.dirname(os.path.abspath(snapshot_path)), "rivals", "*.pt")))
        self.opponents += [Rival(cfg, path) for path in rivals]
        self.per_opponent = cfg.evaluation.battles_per_opponent
        self.played = 0
        self.results = {bot.name: [] for bot in self.opponents}
        self.wants_stop = False
        self.battle = None
        self.trace = BattleTrace(os.environ["CGAME_TRACE"]) if os.environ.get("CGAME_TRACE") else None
        self.choices = choice_log_from_environment()

    def begin_episode(self, info, seed=None):
        self.battle = Battle(info, self.cfg.decision_steps)
        self.tracker = RewardTracker(self.cfg.rewards, info)
        self.opponent = self.opponents[self.played // self.per_opponent].fresh()
        self.net_side = self.played % 2

    def on_step(self, client, result):
        if self.wants_stop:
            return
        battle = self.battle
        snapshots = read_snapshots(client, battle.info)
        net, bot = self.net_side, 1 - self.net_side
        if result != EpisodeResult.RUNNING or battle.decision_due():
            self.tracker.step(snapshots, 1.0, battle.books)
        if result != EpisodeResult.RUNNING:
            self._record(result, battle)
            return
        if battle.decision_due():
            observations = battle.observe(snapshots, self.normalizer, False)
            actions, _, _ = select_actions(self.model, [observations[net]], True)
            switched = battle.apply(net, actions[0], control_mask(observations[net]), net == 1)
            self.tracker.charge_switches(net, switched, control_mask(observations[net]))
            if self.choices is not None:
                self.choices.record(battle.books[net], observations[net])
            self.opponent.command(battle, snapshots, observations, bot)
        if self.trace is not None:
            self.trace.step(self.played, battle, snapshots, net, self.opponent.name)
        battle.carry_out(client, snapshots)

    def _record(self, result, battle):
        seconds = battle.steps * battle.info.ticks_per_decision * battle.info.tick_dt
        entry = {"outcome": outcome_for(result, self.net_side), "seconds": seconds}
        if self.trace is not None:
            self.trace.finish(entry["outcome"])
        if self.choices is not None:
            self.choices.save()
        entry.update(self.tracker.summary(self.net_side))
        self.results[self.opponent.name].append(entry)
        self.played += 1
        if self.played >= self.per_opponent * len(self.opponents):
            self._write()
            self.wants_stop = True

    def _write(self):
        new_file = not os.path.exists(self.log_path)
        with open(self.log_path, "a") as log:
            if new_file:
                log.write(EVAL_HEADER)
            for name, entries in self.results.items():
                outcomes = [entry["outcome"] for entry in entries]
                wins = outcomes.count("win")
                losses = outcomes.count("loss")
                draws = len(outcomes) - wins - losses
                mean = {key: float(np.mean([entry[key] for entry in entries])) for key in ("seconds", "crowding", "switching", "matchup")}
                log.write(f"{self.update},{name},{len(entries)},{wins},{losses},{draws},{wins / max(len(entries), 1):.3f},"
                          f"{mean['seconds']:.0f},{mean['crowding']:.4f},{mean['switching']:.4f},{mean['matchup']:.4f},"
                          + ",".join(f"{np.nanmean([entry[key] for entry in entries]):.4f}" for key in EXTRA_COLUMNS) + "\n")

    def on_exit(self):
        pass


def evaluator_from_environment(cfg):
    snapshot = os.environ.get("CGAME_EVAL")
    if not snapshot:
        return None
    cfg.evaluation.battles_per_opponent = int(os.environ.get("CGAME_EVAL_BATTLES", cfg.evaluation.battles_per_opponent))
    cfg.evaluation.opponents = [name for name in os.environ.get("CGAME_EVAL_BOTS", "").split(",") if name] or cfg.evaluation.opponents
    return Evaluator(cfg, snapshot, os.environ["CGAME_EVAL_LOG"], int(os.environ.get("CGAME_EVAL_UPDATE", "0")))
