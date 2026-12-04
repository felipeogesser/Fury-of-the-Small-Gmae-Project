import os

import numpy as np

from geometry import finite_positions, footprint, melee_contact, present_of

TRACE_EVERY = 2
HEADER = "battle,step,side,i,type,x,y,radius,lifecycle,engaged,slot_x,slot_y,kind,hp,winner,formed,facing\n"


class BattleTrace:

    def __init__(self, directory):
        self.directory = directory
        os.makedirs(directory, exist_ok=True)
        self.file = None
        self.battle = -1

    def step(self, battle_index, battle, snapshots, net, opponent_name):
        if battle_index != self.battle:
            self.close()
            self.battle = battle_index
            path = os.path.join(self.directory, f"battle_{battle_index:03d}_{opponent_name}.csv")
            self.file = open(path, "w")
            self.file.write(HEADER)
        if battle.steps % TRACE_EVERY:
            return
        info = battle.info
        count = info.battalion_count
        rows = []
        for side, army in ((0, net), (1, 1 - net)):
            own, enemy = snapshots[army], snapshots[1 - army]
            x, y = finite_positions(own, info)
            radius = footprint(own)[2]
            present = present_of(own, count)
            engaged = melee_contact(own, enemy, info, count)
            line = battle.books[army].line
            kinds = battle.books[army].kind
            brain = battle.books[army].cavalry
            for i in np.flatnonzero(present[:count]):
                slot = line.get(int(i))
                sx, sy = (slot[0], slot[1]) if slot is not None else (np.nan, np.nan)
                rows.append(f"{self.battle},{battle.steps},{side},{i},{int(own['battalion_type'][i])},{x[i]:.0f},{y[i]:.0f},{radius[i]:.0f},"
                            f"{int(own['lifecycle_state'][i])},{int(engaged[i])},{sx:.0f},{sy:.0f},{10 + brain.state[int(i)] if int(i) in brain.state else int(kinds[i])},{own['hp'][i]:.0f},{brain.target.get(int(i), -1)},{int(own['is_bracing'][i])},{float(own['facing'][i]):.3f}\n")
        self.file.write("".join(rows))

    def finish(self, outcome):
        if self.file is not None:
            self.file.write(f"{self.battle},-1,-1,-1,-1,0,0,0,0,0,0,0,0,0,{outcome}\n")

    def close(self):
        if self.file is not None:
            self.file.close()
            self.file = None
