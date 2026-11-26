#ifndef AUDIO_H
#define AUDIO_H

#include "scenes.h"

void audio_init(void);
void audio_shutdown(void);

void audio_scene_entered(enum Scene scene);

void audio_melee_swing(void);
void audio_unit_killed(void);

void audio_set_music_volume(int level);
void audio_set_sfx_volume(int level);

#endif
