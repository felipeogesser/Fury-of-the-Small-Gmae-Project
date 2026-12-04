#ifndef GAME_SETTINGS_H
#define GAME_SETTINGS_H

enum Setting {
    SETTING_FULLSCREEN,
    SETTING_MUSIC_VOLUME,
    SETTING_SFX_VOLUME,
    SETTING_LANGUAGE,
    SETTING_TUTORIAL,
    SETTING_LANGUAGE_CHOSEN,
    SETTING_COUNT
};

void game_settings_load(void);
void game_settings_apply_all(void);

int game_settings_get(enum Setting setting);
void game_settings_set(enum Setting setting, int value);
void game_settings_toggle(enum Setting setting);
void game_settings_step(enum Setting setting, int delta);

#endif
