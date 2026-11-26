#include "battle_launch.h"
#include "audio.h"
#include <stdbool.h>

#define BATTLE_LAUNCH_LOADING_SECONDS 1.5f

enum LaunchPhase {
    LAUNCH_IDLE,
    LAUNCH_CALL,
    LAUNCH_LOADING
};

static enum LaunchPhase phase = LAUNCH_IDLE;
static float loading_left = 0.0f;

void battle_launch_begin(void) {

    if (phase != LAUNCH_IDLE) return;
    phase = LAUNCH_CALL;
    audio_play(SOUND_BATTLE_CALL);

}

void battle_launch_cancel(void) {

    phase = LAUNCH_IDLE;

}

_Bool battle_launch_is_active(void) {

    return phase != LAUNCH_IDLE;

}

_Bool battle_launch_is_loading(void) {

    return phase == LAUNCH_LOADING;

}

_Bool battle_launch_advance(float dt) {

    if (phase == LAUNCH_CALL && !audio_is_playing(SOUND_BATTLE_CALL)) {
        phase = LAUNCH_LOADING;
        loading_left = BATTLE_LAUNCH_LOADING_SECONDS;
        return false;
    }

    if (phase != LAUNCH_LOADING) return false;

    loading_left -= dt;
    if (loading_left > 0.0f) return false;

    phase = LAUNCH_IDLE;
    return true;

}
