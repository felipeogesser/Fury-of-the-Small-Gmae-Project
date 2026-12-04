#include "language_prompt.h"
#include "game_settings.h"
#include "localization.h"
#include "ui.h"
#include "window_settings.h"
#include <stdbool.h>

#define PANEL_W 900
#define PANEL_H 400
#define BUTTON_W 300
#define BUTTON_H 70
#define BUTTON_GAP 60

static const char *const question_english = "Choose your language";
static const char *const question_portuguese = "Escolha seu idioma";

static UiButton buttons[LANGUAGE_COUNT];

static SDL_Rect panel_rect(void) {

    return (SDL_Rect){((int)WINDOW_SIZE_X - PANEL_W) / 2, ((int)WINDOW_SIZE_Y - PANEL_H) / 2, PANEL_W, PANEL_H};

}

void language_prompt_reset(void) {

    const SDL_Rect panel = panel_rect();
    const int center_x = panel.x + panel.w / 2;
    const int y = panel.y + panel.h - 60 - BUTTON_H;
    const int offset = (BUTTON_W + BUTTON_GAP) / 2;
    buttons[LANGUAGE_ENGLISH] = ui_button(center_x - offset, y, BUTTON_W, BUTTON_H, "English", true);
    buttons[LANGUAGE_PORTUGUESE] = ui_button(center_x + offset, y, BUTTON_W, BUTTON_H, "Português", true);

}

_Bool language_prompt_is_open(void) {

    return game_settings_get(SETTING_LANGUAGE_CHOSEN) == 0;

}

_Bool language_prompt_input(const SDL_Event *e) {

    if (!language_prompt_is_open()) return false;

    for (int language = 0; language < LANGUAGE_COUNT; language++) {
        if (!ui_button_event(&buttons[language], e)) continue;
        game_settings_set(SETTING_LANGUAGE, language);
        game_settings_set(SETTING_LANGUAGE_CHOSEN, 1);
        break;
    }
    return true;

}

void language_prompt_render(void) {

    if (!language_prompt_is_open()) return;

    ui_fill((SDL_Rect){0, 0, (int)WINDOW_SIZE_X, (int)WINDOW_SIZE_Y}, (SDL_Color){0, 0, 0, 160});

    const SDL_Rect panel = panel_rect();
    ui_fill((SDL_Rect){panel.x + 6, panel.y + 8, panel.w, panel.h}, (SDL_Color){0, 0, 0, 110});
    ui_fill(panel, (SDL_Color){ui_color_panel.r, ui_color_panel.g, ui_color_panel.b, 250});
    ui_fill((SDL_Rect){panel.x, panel.y, panel.w, 5}, ui_color_accent);
    ui_frame(panel, ui_color_panel_edge, 2);

    const int center_x = panel.x + panel.w / 2;
    ui_text(UI_FONT_HEADING, question_english, center_x, panel.y + 60, ui_color_accent, UI_ALIGN_CENTER);
    ui_text(UI_FONT_HEADING, question_portuguese, center_x, panel.y + 60 + ui_font_height(UI_FONT_HEADING) + 10, ui_color_text, UI_ALIGN_CENTER);

    for (int language = 0; language < LANGUAGE_COUNT; language++) ui_button_render(&buttons[language]);

}
