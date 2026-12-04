#include "keybindings.h"
#include "ui.h"

#define KEYBINDINGS_TITLE_H 40
#define KEYBINDINGS_ROW_H 30
#define KEYBINDINGS_KEY_W 200
#define KEYBINDINGS_KEY_PAD 24
#define KEYBINDINGS_COLUMN_GAP 60

static const Keybinding general_bindings[] = {
    {"H / F1", TEXT_COUNT, TEXT_ACTION_TOGGLE_CONTROLS},
    {"Esc", TEXT_COUNT, TEXT_ACTION_CLOSE_OR_BACK}
};

static const Keybinding deployment_bindings[] = {
    {NULL, TEXT_KEY_HOLD_AND_DRAG, TEXT_ACTION_MOVE_GENERAL},
    {NULL, TEXT_KEY_CLICK_GENERAL, TEXT_ACTION_GENERAL_STATS},
    {NULL, TEXT_KEY_DRAG_RESERVES, TEXT_ACTION_SCROLL_RESERVES}
};

static const Keybinding battle_bindings[] = {
    {NULL, TEXT_KEY_SPACE, TEXT_ACTION_PAUSE},
    {"1 / 2 / 3", TEXT_COUNT, TEXT_ACTION_SPEED},
    {NULL, TEXT_KEY_ARROWS, TEXT_ACTION_MOVE_CAMERA},
    {"Shift", TEXT_COUNT, TEXT_ACTION_MOVE_CAMERA_FAST},
    {NULL, TEXT_KEY_MOUSE_WHEEL, TEXT_ACTION_ZOOM},
    {NULL, TEXT_KEY_HOLD_Q, TEXT_ACTION_MARK_ARMIES},
    {"Tab", TEXT_COUNT, TEXT_ACTION_SWITCH_CARDS},
    {NULL, TEXT_KEY_CLICK_CARD, TEXT_ACTION_BATTALION_STATS},
    {NULL, TEXT_KEY_CLICK_UNIT, TEXT_ACTION_SELECT_BATTALION}
};

static const KeybindingGroup groups[] = {
    {TEXT_BINDINGS_EVERYWHERE, general_bindings, sizeof(general_bindings) / sizeof(general_bindings[0])},
    {TEXT_BINDINGS_DEPLOYMENT, deployment_bindings, sizeof(deployment_bindings) / sizeof(deployment_bindings[0])},
    {TEXT_BINDINGS_BATTLE, battle_bindings, sizeof(battle_bindings) / sizeof(battle_bindings[0])}
};

#define GROUP_COUNT (sizeof(groups) / sizeof(groups[0]))

unsigned int keybinding_group_count(void) {

    return GROUP_COUNT;

}

const KeybindingGroup *keybinding_group(unsigned int index) {

    return index < GROUP_COUNT ? &groups[index] : NULL;

}

static int group_height(const KeybindingGroup *group) {

    return KEYBINDINGS_TITLE_H + (int)group->count * KEYBINDINGS_ROW_H;

}

int keybindings_height(void) {

    const int left = group_height(&groups[0]) + 24 + group_height(&groups[1]);
    const int right = group_height(&groups[2]);
    return left > right ? left : right;

}

static const char *key_label(const Keybinding *binding) {

    return binding->key != NULL ? binding->key : localized(binding->key_text);

}

static int key_column_width(void) {

    int width = KEYBINDINGS_KEY_W;
    for (unsigned int g = 0; g < GROUP_COUNT; g++) {
        for (unsigned int i = 0; i < groups[g].count; i++) {
            const int needed = ui_text_width(UI_FONT_SMALL, key_label(&groups[g].bindings[i])) + KEYBINDINGS_KEY_PAD;
            if (needed > width) width = needed;
        }
    }
    return width;

}

static void render_group(const KeybindingGroup *group, int x, int y, int w) {

    const int key_w = key_column_width();
    ui_text(UI_FONT_BUTTON, localized(group->title), x, y, ui_color_accent, UI_ALIGN_LEFT);
    ui_fill((SDL_Rect){x, y + KEYBINDINGS_TITLE_H - 8, w, 1}, ui_color_panel_edge);
    y += KEYBINDINGS_TITLE_H;

    for (unsigned int i = 0; i < group->count; i++) {

        const int row_y = y + (int)i * KEYBINDINGS_ROW_H;
        if (i % 2 == 0) ui_fill((SDL_Rect){x - 6, row_y - 2, w + 12, KEYBINDINGS_ROW_H}, (SDL_Color){255, 255, 255, 8});
        ui_text(UI_FONT_SMALL, key_label(&group->bindings[i]), x, row_y + 2, ui_color_text, UI_ALIGN_LEFT);
        ui_text(UI_FONT_SMALL, localized(group->bindings[i].action), x + key_w, row_y + 2, ui_color_muted, UI_ALIGN_LEFT);

    }

}

void keybindings_render(SDL_Rect area) {

    const int column_w = (area.w - KEYBINDINGS_COLUMN_GAP) / 2;
    render_group(&groups[0], area.x, area.y, column_w);
    render_group(&groups[1], area.x, area.y + group_height(&groups[0]) + 24, column_w);
    render_group(&groups[2], area.x + column_w + KEYBINDINGS_COLUMN_GAP, area.y, column_w);

}
