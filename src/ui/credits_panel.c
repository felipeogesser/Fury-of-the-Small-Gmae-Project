#include "credits_panel.h"
#include "localization.h"
#include "ui.h"
#include "window_settings.h"
#include <stdbool.h>

#define PANEL_W 1400
#define PANEL_H 860
#define PANEL_PAD 50
#define SECTIONS_TOP 120
#define COLUMN_GAP 60
#define SECTION_GAP 30
#define ENTRY_GAP 10

typedef struct CreditEntry {

    const char *work;
    const char *author;
    enum Text work_text;
    enum Text author_text;

} CreditEntry;

typedef struct CreditSection {

    enum Text heading;
    int column;
    const CreditEntry *entries;
    int count;

} CreditSection;

static const CreditEntry music[] = {
    {.work_text = TEXT_CREDITS_MENU_THEME, .author_text = TEXT_CREDITS_CUSTOM_MADE},
    {.work_text = TEXT_CREDITS_BATTLE_THEME, .author_text = TEXT_CREDITS_CUSTOM_MADE}
};

static const CreditEntry sounds[] = {
    {.work = "Mistery", .author = "lolo_s · Pixabay"},
    {.work = "Confirm Tap", .author = "existentialtaco · Pixabay"},
    {.work = "Sword Slice", .author = "Dragon Studio · Pixabay"},
    {.work = "Battle Horn", .author = "freesound_community · Pixabay"},
    {.work = "Medieval Fanfare", .author = "freesound_community · Pixabay"},
    {.work = "War Horn Villain", .author = "Source needed"}
};

static const CreditEntry sprites[] = {
    {.work = "Tiny RPG Character Asset Pack", .author = "Zerie · zerie.itch.io/tiny-rpg-character-asset-pack"}
};

static const CreditEntry fonts[] = {
    {.work = "DejaVu Sans, DejaVu Serif", .author = "DejaVu Fonts project"}
};

#define COUNT_OF(array) ((int)(sizeof(array) / sizeof((array)[0])))

static const CreditSection sections[] = {
    {TEXT_CREDITS_MUSIC, 0, music, COUNT_OF(music)},
    {TEXT_CREDITS_SOUND_EFFECTS, 0, sounds, COUNT_OF(sounds)},
    {TEXT_CREDITS_SPRITES, 1, sprites, COUNT_OF(sprites)},
    {TEXT_CREDITS_FONTS, 1, fonts, COUNT_OF(fonts)}
};

typedef struct CreditsPanel {

    _Bool is_open;
    _Bool is_outside_pressed;

} CreditsPanel;

static CreditsPanel panel = {0};

static _Bool point_in(int x, int y, SDL_Rect rect) {

    return x >= rect.x && x < rect.x + rect.w && y >= rect.y && y < rect.y + rect.h;

}

static SDL_Rect panel_rect(void) {

    return (SDL_Rect){((int)WINDOW_SIZE_X - PANEL_W) / 2, ((int)WINDOW_SIZE_Y - PANEL_H) / 2, PANEL_W, PANEL_H};

}

void credits_panel_reset(void) {

    panel.is_open = false;
    panel.is_outside_pressed = false;

}

void credits_panel_open(void) {

    panel.is_open = true;
    panel.is_outside_pressed = false;

}

_Bool credits_panel_is_open(void) {

    return panel.is_open;

}

_Bool credits_panel_input(const SDL_Event *e) {

    if (!panel.is_open) return false;

    if (e->type == SDL_KEYDOWN && e->key.keysym.sym == SDLK_ESCAPE) panel.is_open = false;

    if (e->type == SDL_MOUSEBUTTONDOWN && e->button.button == SDL_BUTTON_LEFT) {
        panel.is_outside_pressed = !point_in(e->button.x, e->button.y, panel_rect());
    }

    if (e->type == SDL_MOUSEBUTTONUP && e->button.button == SDL_BUTTON_LEFT) {
        if (panel.is_outside_pressed && !point_in(e->button.x, e->button.y, panel_rect())) panel.is_open = false;
        panel.is_outside_pressed = false;
    }

    const _Bool is_mouse = e->type == SDL_MOUSEBUTTONDOWN || e->type == SDL_MOUSEBUTTONUP || e->type == SDL_MOUSEWHEEL || e->type == SDL_MOUSEMOTION;
    const _Bool is_key = e->type == SDL_KEYDOWN || e->type == SDL_KEYUP;
    return is_mouse || is_key;

}

static const char *entry_text(const char *text, enum Text fallback) {

    return text != NULL ? text : localized(fallback);

}

static int render_section(const CreditSection *section, int x, int y) {

    const int heading_h = ui_font_height(UI_FONT_BODY);
    const int work_h = ui_font_height(UI_FONT_BODY);
    const int author_h = ui_font_height(UI_FONT_SMALL);

    ui_text(UI_FONT_BODY, localized(section->heading), x, y, ui_color_accent, UI_ALIGN_LEFT);
    y += heading_h + ENTRY_GAP;

    for (int i = 0; i < section->count; i++) {
        ui_text(UI_FONT_BODY, entry_text(section->entries[i].work, section->entries[i].work_text), x, y, ui_color_text, UI_ALIGN_LEFT);
        ui_text(UI_FONT_SMALL, entry_text(section->entries[i].author, section->entries[i].author_text), x, y + work_h, ui_color_muted, UI_ALIGN_LEFT);
        y += work_h + author_h + ENTRY_GAP;
    }
    return y + SECTION_GAP;

}

void credits_panel_render(void) {

    if (!panel.is_open) return;

    ui_fill((SDL_Rect){0, 0, (int)WINDOW_SIZE_X, (int)WINDOW_SIZE_Y}, (SDL_Color){0, 0, 0, 120});

    const SDL_Rect outer = panel_rect();
    ui_fill((SDL_Rect){outer.x + 6, outer.y + 8, outer.w, outer.h}, (SDL_Color){0, 0, 0, 110});
    ui_fill(outer, (SDL_Color){ui_color_panel.r, ui_color_panel.g, ui_color_panel.b, 248});
    ui_fill((SDL_Rect){outer.x, outer.y, outer.w, 5}, ui_color_accent);
    ui_frame(outer, ui_color_panel_edge, 2);

    ui_text(UI_FONT_HEADING, localized(TEXT_CREDITS), outer.x + PANEL_PAD, outer.y + 28, ui_color_accent, UI_ALIGN_LEFT);
    ui_text(UI_FONT_SMALL, localized(TEXT_GLOSSARY_HINT), outer.x + outer.w - PANEL_PAD, outer.y + 44, ui_color_muted, UI_ALIGN_RIGHT);

    const int column_w = (outer.w - 2 * PANEL_PAD - COLUMN_GAP) / 2;
    int column_y[2] = {outer.y + SECTIONS_TOP, outer.y + SECTIONS_TOP};
    for (int i = 0; i < COUNT_OF(sections); i++) {
        const int column = sections[i].column;
        const int x = outer.x + PANEL_PAD + column * (column_w + COLUMN_GAP);
        column_y[column] = render_section(&sections[i], x, column_y[column]);
    }

}
