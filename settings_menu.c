#include "settings_menu.h"
#include "game_settings.h"
#include "keybindings.h"
#include "localization.h"
#include "scene_handler.h"
#include "scenes.h"
#include "ui.h"
#include "window_settings.h"
#include <stdbool.h>
#include <stdio.h>

#define SETTINGS_PANEL_WIDTH 1120
#define SETTINGS_ROW_HEIGHT 62
#define SETTINGS_PAD 60
#define SETTINGS_COLUMN_GAP 60
#define SETTINGS_ROWS_Y 120
#define SETTINGS_ROW_GAP 80
#define SETTINGS_TOGGLE_WIDTH 220
#define SETTINGS_STEP_WIDTH 60
#define SETTINGS_STEP_OFFSET 80
#define SETTINGS_CONTROLS_Y 390
#define SETTINGS_BINDINGS_Y 460

enum ToggleRow {
    TOGGLE_FULLSCREEN,
    TOGGLE_LANGUAGE,
    TOGGLE_TUTORIAL,
    TOGGLE_ROW_COUNT
};

enum VolumeRow {
    VOLUME_MUSIC,
    VOLUME_SFX,
    VOLUME_ROW_COUNT
};

typedef struct ToggleControl {

    enum Setting setting;
    enum Text label;
    UiButton button;

} ToggleControl;

typedef struct VolumeControl {

    enum Setting setting;
    enum Text label;
    UiButton down;
    UiButton up;

} VolumeControl;

static UiButton back_button = {0};
static ToggleControl toggle_controls[TOGGLE_ROW_COUNT] = {
    [TOGGLE_FULLSCREEN] = {.setting = SETTING_FULLSCREEN, .label = TEXT_FULLSCREEN},
    [TOGGLE_LANGUAGE] = {.setting = SETTING_LANGUAGE, .label = TEXT_LANGUAGE},
    [TOGGLE_TUTORIAL] = {.setting = SETTING_TUTORIAL, .label = TEXT_START_WITH_TUTORIAL}
};
static VolumeControl volume_controls[VOLUME_ROW_COUNT] = {
    [VOLUME_MUSIC] = {.setting = SETTING_MUSIC_VOLUME, .label = TEXT_MUSIC_VOLUME},
    [VOLUME_SFX] = {.setting = SETTING_SFX_VOLUME, .label = TEXT_EFFECTS_VOLUME}
};

static int panel_height(void) {

    return SETTINGS_BINDINGS_Y + keybindings_height() + 40 + SETTINGS_ROW_HEIGHT + 40;

}

static SDL_Rect panel_rect(void) {

    const int h = panel_height();
    return (SDL_Rect){((int)WINDOW_SIZE_X - SETTINGS_PANEL_WIDTH) / 2, ((int)WINDOW_SIZE_Y - h) / 2, SETTINGS_PANEL_WIDTH, h};

}

static int column_width(void) {

    return (SETTINGS_PANEL_WIDTH - 2 * SETTINGS_PAD - SETTINGS_COLUMN_GAP) / 2;

}

static int column_x(int column) {

    return panel_rect().x + SETTINGS_PAD + column * (column_width() + SETTINGS_COLUMN_GAP);

}

static int row_y(int row) {

    return panel_rect().y + SETTINGS_ROWS_Y + row * SETTINGS_ROW_GAP;

}

static int control_center_x(int column) {

    return column_x(column) + column_width() - SETTINGS_TOGGLE_WIDTH / 2;

}

static const char *toggle_value(enum Setting setting) {

    if (setting == SETTING_LANGUAGE) return localized(TEXT_LANGUAGE_NAME);
    return localized(game_settings_get(setting) ? TEXT_ON : TEXT_OFF);

}

static void render_row_label(enum Text label, int column, int y) {

    const int label_y = y + (SETTINGS_ROW_HEIGHT - ui_font_height(UI_FONT_BODY)) / 2;
    ui_text(UI_FONT_BODY, localized(label), column_x(column), label_y, ui_color_text, UI_ALIGN_LEFT);

}

void settings_menu_init(void) {

    for (int i = 0; i < TOGGLE_ROW_COUNT; i++) {
        toggle_controls[i].button = ui_button(control_center_x(0), row_y(i), SETTINGS_TOGGLE_WIDTH, SETTINGS_ROW_HEIGHT, "", true);
    }
    for (int i = 0; i < VOLUME_ROW_COUNT; i++) {
        const int center_x = control_center_x(1);
        volume_controls[i].down = ui_button(center_x - SETTINGS_STEP_OFFSET, row_y(i), SETTINGS_STEP_WIDTH, SETTINGS_ROW_HEIGHT, "-", true);
        volume_controls[i].up = ui_button(center_x + SETTINGS_STEP_OFFSET, row_y(i), SETTINGS_STEP_WIDTH, SETTINGS_ROW_HEIGHT, "+", true);
    }
    const SDL_Rect panel = panel_rect();
    back_button = ui_button(panel.x + panel.w / 2, panel.y + panel.h - 40 - SETTINGS_ROW_HEIGHT, 300, SETTINGS_ROW_HEIGHT, "", true);

}

void settings_menu_input(SDL_Event *e) {

    if (e->type == SDL_KEYDOWN && e->key.keysym.sym == SDLK_ESCAPE) {
        scene_switch(MAIN_MENU);
        return;
    }

    for (int i = 0; i < TOGGLE_ROW_COUNT; i++) {
        if (ui_button_event(&toggle_controls[i].button, e)) {
            game_settings_toggle(toggle_controls[i].setting);
            return;
        }
    }

    for (int i = 0; i < VOLUME_ROW_COUNT; i++) {
        if (ui_button_event(&volume_controls[i].down, e)) {
            game_settings_step(volume_controls[i].setting, -1);
            return;
        }
        if (ui_button_event(&volume_controls[i].up, e)) {
            game_settings_step(volume_controls[i].setting, 1);
            return;
        }
    }

    if (ui_button_event(&back_button, e)) {
        scene_switch(MAIN_MENU);
        return;
    }

}

void settings_menu_render(void) {

    ui_backdrop();

    const SDL_Rect panel = panel_rect();
    ui_panel(panel);

    ui_text(UI_FONT_HEADING, localized(TEXT_SETTINGS), panel.x + panel.w / 2, panel.y + 36, ui_color_accent, UI_ALIGN_CENTER);

    for (int i = 0; i < TOGGLE_ROW_COUNT; i++) {
        ToggleControl *control = &toggle_controls[i];
        render_row_label(control->label, 0, control->button.rect.y);
        control->button.label = toggle_value(control->setting);
        ui_button_render(&control->button);
    }

    for (int i = 0; i < VOLUME_ROW_COUNT; i++) {
        const VolumeControl *control = &volume_controls[i];
        const int value_x = (control->down.rect.x + control->up.rect.x + control->up.rect.w) / 2;
        const int value_y = control->down.rect.y + (SETTINGS_ROW_HEIGHT - ui_font_height(UI_FONT_BODY)) / 2;
        char value[8];
        snprintf(value, sizeof(value), "%d", game_settings_get(control->setting));
        render_row_label(control->label, 1, control->down.rect.y);
        ui_text(UI_FONT_BODY, value, value_x, value_y, ui_color_text, UI_ALIGN_CENTER);
        ui_button_render(&control->down);
        ui_button_render(&control->up);
    }

    ui_text(UI_FONT_BODY, localized(TEXT_CONTROLS), panel.x + SETTINGS_PAD, panel.y + SETTINGS_CONTROLS_Y, ui_color_text, UI_ALIGN_LEFT);
    ui_text(UI_FONT_SMALL, localized(TEXT_CONTROLS_FIXED), panel.x + panel.w - SETTINGS_PAD, panel.y + SETTINGS_CONTROLS_Y + 6, ui_color_muted, UI_ALIGN_RIGHT);
    ui_fill((SDL_Rect){panel.x + SETTINGS_PAD, panel.y + SETTINGS_CONTROLS_Y + 40, panel.w - 2 * SETTINGS_PAD, 1}, ui_color_panel_edge);
    keybindings_render((SDL_Rect){panel.x + SETTINGS_PAD, panel.y + SETTINGS_BINDINGS_Y, panel.w - 2 * SETTINGS_PAD, keybindings_height()});

    back_button.label = localized(TEXT_BACK);
    ui_button_render(&back_button);

}

void settings_menu_destroy(void) {

}
