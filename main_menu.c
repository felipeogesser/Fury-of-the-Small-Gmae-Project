#include "main_menu.h"
#include "main_menu_internal.h"
#include "credits_panel.h"
#include "engine_internal.h"
#include "language_prompt.h"
#include "localization.h"
#include "run.h"
#include "save.h"
#include "scene_handler.h"
#include "scenes.h"
#include "tutorial.h"
#include "ui.h"
#include "window_settings.h"
#include <stdbool.h>

#define MAIN_MENU_TITLE "Fury of the Small"
#define MAIN_MENU_BUTTON_WIDTH 380
#define MAIN_MENU_BUTTON_HEIGHT 66
#define MAIN_MENU_BUTTON_GAP 20
#define MAIN_MENU_BUTTONS_TOP 400

static MainMenu main_menu = {0};

void main_menu_init(void) {

    engine.main_menu = &main_menu;

    static const enum Text labels[MAIN_MENU_BUTTON_COUNT] = {
        [MAIN_MENU_NEW_RUN] = TEXT_NEW_RUN,
        [MAIN_MENU_CONTINUE] = TEXT_CONTINUE,
        [MAIN_MENU_LOAD] = TEXT_LOAD_GAME,
        [MAIN_MENU_SETTINGS] = TEXT_SETTINGS,
        [MAIN_MENU_CREDITS] = TEXT_CREDITS,
        [MAIN_MENU_QUIT] = TEXT_QUIT
    };

    const int center_x = (int)WINDOW_SIZE_X / 2;
    for (unsigned int i = 0; i < MAIN_MENU_BUTTON_COUNT; i++) {

        const int y = MAIN_MENU_BUTTONS_TOP + (int)i * (MAIN_MENU_BUTTON_HEIGHT + MAIN_MENU_BUTTON_GAP);
        main_menu.buttons[i] = ui_button(center_x, y, MAIN_MENU_BUTTON_WIDTH, MAIN_MENU_BUTTON_HEIGHT, localized(labels[i]), true);

    }

    const _Bool has_saves = save_has_any();
    main_menu.buttons[MAIN_MENU_CONTINUE].is_enabled = has_saves;
    main_menu.buttons[MAIN_MENU_LOAD].is_enabled = has_saves;
    credits_panel_reset();
    language_prompt_reset();

}

void main_menu_input(SDL_Event *e) {

    if (language_prompt_is_open()) {
        language_prompt_input(e);
        if (!language_prompt_is_open()) main_menu_init();
        return;
    }

    if (credits_panel_input(e)) return;

    if (ui_button_event(&main_menu.buttons[MAIN_MENU_NEW_RUN], e)) {
        tutorial_prepare_new_run();
        run_new();
        scene_switch(STAGE_MAP);
        return;
    }

    if (ui_button_event(&main_menu.buttons[MAIN_MENU_CONTINUE], e)) {
        const enum Scene scene = save_open_latest();
        if (scene != SCENE_NONE) scene_switch(scene);
        return;
    }

    if (ui_button_event(&main_menu.buttons[MAIN_MENU_LOAD], e)) {
        scene_switch(LOAD_MENU);
        return;
    }

    if (ui_button_event(&main_menu.buttons[MAIN_MENU_SETTINGS], e)) {
        scene_switch(SETTINGS);
        return;
    }

    if (ui_button_event(&main_menu.buttons[MAIN_MENU_CREDITS], e)) {
        credits_panel_open();
        return;
    }

    if (ui_button_event(&main_menu.buttons[MAIN_MENU_QUIT], e)) {
        engine.window_running = false;
        return;
    }

}

void main_menu_render(void) {

    ui_backdrop();

    const int center_x = (int)WINDOW_SIZE_X / 2;
    ui_text(UI_FONT_TITLE, MAIN_MENU_TITLE, center_x + 4, 184, (SDL_Color){0, 0, 0, 140}, UI_ALIGN_CENTER);
    ui_text(UI_FONT_TITLE, MAIN_MENU_TITLE, center_x, 180, ui_color_accent, UI_ALIGN_CENTER);

    for (unsigned int i = 0; i < MAIN_MENU_BUTTON_COUNT; i++) ui_button_render(&main_menu.buttons[i]);

    ui_text(UI_FONT_SMALL, localized(TEXT_ESC_TO_QUIT), center_x, (int)WINDOW_SIZE_Y - 48, ui_color_muted, UI_ALIGN_CENTER);
    credits_panel_render();
    language_prompt_render();

}

void main_menu_destroy(void) {

}
