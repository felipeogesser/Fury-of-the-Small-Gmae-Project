#ifndef BATTLE_LAUNCH_H
#define BATTLE_LAUNCH_H

void battle_launch_begin(void);
void battle_launch_cancel(void);
_Bool battle_launch_is_active(void);
_Bool battle_launch_is_loading(void);
_Bool battle_launch_advance(void);
void battle_launch_render(void);

#endif
