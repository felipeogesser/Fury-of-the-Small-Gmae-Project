#ifndef AUDIO_H
#define AUDIO_H

#include "scenes.h"

enum Sound {
    SOUND_LAUNCH,
    SOUND_BUTTON,
    SOUND_BATTLE_CALL,
    SOUND_BATTLE_START,
    SOUND_VICTORY,
    SOUND_DEFEAT,
    SOUND_COUNT
};

void audio_init(void);
void audio_shutdown(void);
void audio_update(void);

void audio_play(enum Sound sound);
_Bool audio_is_playing(enum Sound sound);

void audio_scene_entered(enum Scene scene);
void audio_battle_engaged(void);
void audio_battle_paused(_Bool is_paused);
void audio_battle_ended(_Bool is_victory);

void audio_set_music_volume(int level);
void audio_set_sfx_volume(int level);

#endif
