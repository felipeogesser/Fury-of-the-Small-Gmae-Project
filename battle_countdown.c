#include "battle_countdown.h"
#include "localization.h"
#include "audio.h"
#include "engine_internal.h"
#include "ui.h"
#include "window_settings.h"
#include <math.h>
#include <stdbool.h>
#include <stdio.h>

#define BATTLE_COUNTDOWN_SECONDS 3.0f

static float remaining = 0.0f;

void battle_countdown_reset(void) {

    remaining = engine.has_program_been_initialized_with_ai_bypass ? 0.0f : BATTLE_COUNTDOWN_SECONDS;

}

_Bool battle_countdown_holds(float dt) {

    if (remaining <= 0.0f) return false;

    remaining -= dt;
    if (remaining > 0.0f) return true;

    remaining = 0.0f;
    audio_play(SOUND_BATTLE_START);
    return false;

}

void battle_countdown_render(void) {

    if (remaining <= 0.0f) return;

    char count[8];
    snprintf(count, sizeof(count), "%d", (int)ceilf(remaining));

    const char *title = localized(TEXT_GET_READY);
    const int title_h = ui_font_height(UI_FONT_HEADING);
    const int count_h = ui_font_height(UI_FONT_TITLE);
    const int w = ui_text_width(UI_FONT_HEADING, title) + 120;
    const SDL_Rect banner = {((int)WINDOW_SIZE_X - w) / 2, 110, w, title_h + count_h + 36};
    ui_fill(banner, (SDL_Color){0, 0, 0, 150});
    ui_text(UI_FONT_HEADING, title, banner.x + banner.w / 2, banner.y + 12, ui_color_text, UI_ALIGN_CENTER);
    ui_text(UI_FONT_TITLE, count, banner.x + banner.w / 2, banner.y + 24 + title_h, ui_color_accent, UI_ALIGN_CENTER);

}
