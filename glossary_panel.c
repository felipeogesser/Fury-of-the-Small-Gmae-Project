#include "glossary_panel.h"
#include "localization.h"
#include "ui.h"
#include "window_settings.h"
#include <stdbool.h>

#define PANEL_W 1700
#define PANEL_H 860
#define PANEL_PAD 40
#define ROWS_TOP 130
#define NAME_COLUMN_W 340
#define BULLET_INDENT 22
#define BUTTON_W 240
#define BUTTON_H 60
#define BUTTON_GAP 20
#define INVENTORY_BUTTON_RIGHT 40
#define ENTRY_TRAITS 2
#define ENTRY_POINTS 2
#define NO_TEXT TEXT_COUNT

typedef struct GlossaryEntry {

    enum Text name;
    enum Text traits[ENTRY_TRAITS];
    enum Text strengths[ENTRY_POINTS];
    enum Text weaknesses[ENTRY_POINTS];

} GlossaryEntry;

static const GlossaryEntry entries[] = {
    {TEXT_TEMPLAR, {TEXT_ANTI_LARGE, TEXT_HEAVY_ARMOR},
     {TEXT_GLOSSARY_TEMPLAR_STRENGTH_1, TEXT_GLOSSARY_TEMPLAR_STRENGTH_2},
     {TEXT_GLOSSARY_TEMPLAR_WEAKNESS_1, TEXT_GLOSSARY_TEMPLAR_WEAKNESS_2}},
    {TEXT_CAVALRY, {TEXT_LARGE, TEXT_MOBILE},
     {TEXT_GLOSSARY_CAVALRY_STRENGTH_1, TEXT_GLOSSARY_CAVALRY_STRENGTH_2},
     {TEXT_GLOSSARY_CAVALRY_WEAKNESS_1, TEXT_GLOSSARY_CAVALRY_WEAKNESS_2}},
    {TEXT_GUARDSMEN, {TEXT_SHIELDED, NO_TEXT},
     {TEXT_GLOSSARY_GUARDSMEN_STRENGTH_1, TEXT_GLOSSARY_GUARDSMEN_STRENGTH_2},
     {TEXT_GLOSSARY_GUARDSMEN_WEAKNESS_1, TEXT_GLOSSARY_GUARDSMEN_WEAKNESS_2}},
    {TEXT_SWORDSMEN, {TEXT_ARMOR_PIERCING, NO_TEXT},
     {TEXT_GLOSSARY_SWORDSMEN_STRENGTH_1, TEXT_GLOSSARY_SWORDSMEN_STRENGTH_2},
     {TEXT_GLOSSARY_SWORDSMEN_WEAKNESS_1, TEXT_GLOSSARY_SWORDSMEN_WEAKNESS_2}},
    {TEXT_ARCHERS, {TEXT_RANGED, NO_TEXT},
     {TEXT_GLOSSARY_ARCHERS_STRENGTH_1, TEXT_GLOSSARY_ARCHERS_STRENGTH_2},
     {TEXT_GLOSSARY_ARCHERS_WEAKNESS_1, TEXT_GLOSSARY_ARCHERS_WEAKNESS_2}}
};

#define ENTRY_COUNT ((int)(sizeof(entries) / sizeof(entries[0])))

typedef struct GlossaryPanel {

    _Bool is_open;
    _Bool is_outside_pressed;
    UiButton button;

} GlossaryPanel;

static GlossaryPanel panel = {0};

static _Bool point_in(int x, int y, SDL_Rect rect) {

    return x >= rect.x && x < rect.x + rect.w && y >= rect.y && y < rect.y + rect.h;

}

static SDL_Rect panel_rect(void) {

    return (SDL_Rect){((int)WINDOW_SIZE_X - PANEL_W) / 2, ((int)WINDOW_SIZE_Y - PANEL_H) / 2, PANEL_W, PANEL_H};

}

static SDL_Rect row_rect(int row) {

    const SDL_Rect outer = panel_rect();
    const int area_h = outer.h - ROWS_TOP - PANEL_PAD;
    const int row_h = area_h / ENTRY_COUNT;
    return (SDL_Rect){outer.x + PANEL_PAD, outer.y + ROWS_TOP + row * row_h, outer.w - 2 * PANEL_PAD, row_h};

}

void glossary_panel_reset(void) {

    const int center_x = (int)WINDOW_SIZE_X - INVENTORY_BUTTON_RIGHT - BUTTON_W - BUTTON_GAP - BUTTON_W / 2;
    panel.is_open = false;
    panel.is_outside_pressed = false;
    panel.button = ui_button(center_x, (int)WINDOW_SIZE_Y - 110, BUTTON_W, BUTTON_H, localized(TEXT_GLOSSARY), true);

}

static void open_input(const SDL_Event *e) {

    if (e->type == SDL_KEYDOWN && e->key.keysym.sym == SDLK_ESCAPE) {
        panel.is_open = false;
        return;
    }

    if (e->type == SDL_MOUSEBUTTONDOWN && e->button.button == SDL_BUTTON_LEFT) {
        panel.is_outside_pressed = !point_in(e->button.x, e->button.y, panel_rect());
        return;
    }

    if (e->type != SDL_MOUSEBUTTONUP || e->button.button != SDL_BUTTON_LEFT) return;
    if (panel.is_outside_pressed && !point_in(e->button.x, e->button.y, panel_rect())) panel.is_open = false;
    panel.is_outside_pressed = false;

}

_Bool glossary_panel_input(const SDL_Event *e) {

    if (panel.is_open) {
        const _Bool is_mouse = e->type == SDL_MOUSEBUTTONDOWN || e->type == SDL_MOUSEBUTTONUP || e->type == SDL_MOUSEWHEEL || e->type == SDL_MOUSEMOTION;
        const _Bool is_key = e->type == SDL_KEYDOWN || e->type == SDL_KEYUP;
        open_input(e);
        return is_mouse || is_key;
    }

    if (ui_button_event(&panel.button, e)) {
        panel.is_open = true;
        panel.is_outside_pressed = false;
        return true;
    }
    return false;

}

static void render_traits(const GlossaryEntry *entry, int x, int y) {

    const int line_h = ui_font_height(UI_FONT_BODY);
    for (int i = 0; i < ENTRY_TRAITS; i++) {
        if (entry->traits[i] == NO_TEXT) continue;
        ui_text(UI_FONT_BODY, localized(entry->traits[i]), x, y + i * line_h, ui_color_accent, UI_ALIGN_LEFT);
    }

}

static void render_points(enum Text heading, const enum Text points[ENTRY_POINTS], SDL_Color color, int x, int y) {

    const int heading_h = ui_font_height(UI_FONT_SMALL);
    const int line_h = ui_font_height(UI_FONT_BODY) + 4;
    ui_text(UI_FONT_SMALL, localized(heading), x, y, color, UI_ALIGN_LEFT);
    for (int i = 0; i < ENTRY_POINTS; i++) {
        const int line_y = y + heading_h + 6 + i * line_h;
        ui_fill((SDL_Rect){x + 4, line_y + line_h / 2 - 4, 6, 6}, color);
        ui_text(UI_FONT_BODY, localized(points[i]), x + BULLET_INDENT, line_y, ui_color_text, UI_ALIGN_LEFT);
    }

}

static void render_row(int row) {

    const GlossaryEntry *entry = &entries[row];
    const SDL_Rect rect = row_rect(row);
    const int points_w = (rect.w - NAME_COLUMN_W) / 2;
    const int top = rect.y + 14;

    if (row > 0) ui_fill((SDL_Rect){rect.x, rect.y, rect.w, 1}, ui_color_panel_edge);

    ui_text(UI_FONT_HEADING, localized(entry->name), rect.x, top, ui_color_text, UI_ALIGN_LEFT);
    render_traits(entry, rect.x, top + ui_font_height(UI_FONT_HEADING) + 6);
    render_points(TEXT_STRENGTHS, entry->strengths, ui_color_success, rect.x + NAME_COLUMN_W, top);
    render_points(TEXT_WEAKNESSES, entry->weaknesses, ui_color_danger, rect.x + NAME_COLUMN_W + points_w, top);

}

void glossary_panel_render(void) {

    if (!panel.is_open) {
        ui_button_render(&panel.button);
        return;
    }

    ui_fill((SDL_Rect){0, 0, (int)WINDOW_SIZE_X, (int)WINDOW_SIZE_Y}, (SDL_Color){0, 0, 0, 120});

    const SDL_Rect outer = panel_rect();
    ui_fill((SDL_Rect){outer.x + 6, outer.y + 8, outer.w, outer.h}, (SDL_Color){0, 0, 0, 110});
    ui_fill(outer, (SDL_Color){ui_color_panel.r, ui_color_panel.g, ui_color_panel.b, 248});
    ui_fill((SDL_Rect){outer.x, outer.y, outer.w, 5}, ui_color_accent);
    ui_frame(outer, ui_color_panel_edge, 2);

    ui_text(UI_FONT_HEADING, localized(TEXT_GLOSSARY), outer.x + PANEL_PAD, outer.y + 28, ui_color_accent, UI_ALIGN_LEFT);
    ui_text(UI_FONT_SMALL, localized(TEXT_GLOSSARY_HINT), outer.x + outer.w - PANEL_PAD, outer.y + 44, ui_color_muted, UI_ALIGN_RIGHT);

    for (int row = 0; row < ENTRY_COUNT; row++) render_row(row);

}
