#include "battle_launch.h"
#include "localization.h"
#include "audio.h"
#include "ui.h"
#include "window_settings.h"
#include <SDL2/SDL.h>
#include <stdbool.h>
#include <stdio.h>

#define BATTLE_LAUNCH_FADE_OUT_MS 600u
#define BATTLE_LAUNCH_LOADING_MS 1500u
#define BATTLE_LAUNCH_FADE_IN_MS 600u
#define BATTLE_LAUNCH_DOT_MS 350u

enum LaunchPhase {
    LAUNCH_IDLE,
    LAUNCH_CALL,
    LAUNCH_FADE_OUT,
    LAUNCH_LOADING,
    LAUNCH_FADE_IN
};

static enum LaunchPhase phase = LAUNCH_IDLE;
static Uint32 phase_start_ms = 0;
static _Bool has_fade_in_started = false;

static void enter(enum LaunchPhase next) {

    phase = next;
    phase_start_ms = SDL_GetTicks();
    has_fade_in_started = false;

}

static Uint32 phase_elapsed_ms(void) {

    return SDL_GetTicks() - phase_start_ms;

}

static void refresh_phase(void) {

    if (phase == LAUNCH_CALL && !audio_is_playing(SOUND_BATTLE_CALL)) enter(LAUNCH_FADE_OUT);
    if (phase == LAUNCH_FADE_OUT && phase_elapsed_ms() >= BATTLE_LAUNCH_FADE_OUT_MS) enter(LAUNCH_LOADING);
    if (phase == LAUNCH_FADE_IN && has_fade_in_started && phase_elapsed_ms() >= BATTLE_LAUNCH_FADE_IN_MS) enter(LAUNCH_IDLE);

}

void battle_launch_begin(void) {

    if (phase != LAUNCH_IDLE) return;
    enter(LAUNCH_CALL);
    audio_play(SOUND_BATTLE_CALL);

}

void battle_launch_cancel(void) {

    enter(LAUNCH_IDLE);

}

_Bool battle_launch_is_active(void) {

    refresh_phase();
    return phase != LAUNCH_IDLE;

}

_Bool battle_launch_is_loading(void) {

    refresh_phase();
    return phase == LAUNCH_LOADING;

}

_Bool battle_launch_advance(void) {

    refresh_phase();
    if (phase != LAUNCH_LOADING || phase_elapsed_ms() < BATTLE_LAUNCH_LOADING_MS) return false;

    enter(LAUNCH_FADE_IN);
    return true;

}

static void render_black(float opacity) {

    if (opacity <= 0.0f) return;
    if (opacity > 1.0f) opacity = 1.0f;
    const SDL_Rect screen = {0, 0, (int)WINDOW_SIZE_X, (int)WINDOW_SIZE_Y};
    ui_fill(screen, (SDL_Color){0, 0, 0, (Uint8)(255.0f * opacity)});

}

static void render_loading_text(void) {

    const int dots = (int)((phase_elapsed_ms() / BATTLE_LAUNCH_DOT_MS) % 4u);
    char full[64];
    char frame[64];
    snprintf(full, sizeof(full), "%s...", localized(TEXT_LOADING));
    snprintf(frame, sizeof(frame), "%s%.*s", localized(TEXT_LOADING), dots, "...");
    const int x = ((int)WINDOW_SIZE_X - ui_text_width(UI_FONT_HEADING, full)) / 2;
    const int y = ((int)WINDOW_SIZE_Y - ui_font_height(UI_FONT_HEADING)) / 2;
    ui_text(UI_FONT_HEADING, frame, x, y, ui_color_text, UI_ALIGN_LEFT);

}

void battle_launch_render(void) {

    refresh_phase();

    switch (phase) {

        case LAUNCH_FADE_OUT:
            render_black((float)phase_elapsed_ms() / (float)BATTLE_LAUNCH_FADE_OUT_MS);
            break;

        case LAUNCH_LOADING:
            render_black(1.0f);
            render_loading_text();
            break;

        case LAUNCH_FADE_IN:
            if (!has_fade_in_started) {
                phase_start_ms = SDL_GetTicks();
                has_fade_in_started = true;
            }
            render_black(1.0f - (float)phase_elapsed_ms() / (float)BATTLE_LAUNCH_FADE_IN_MS);
            break;

        case LAUNCH_IDLE:
        case LAUNCH_CALL:
            break;

    }

}
