#ifndef KEYBINDINGS_H
#define KEYBINDINGS_H

#include "localization.h"
#include <SDL2/SDL.h>

typedef struct Keybinding {

    const char *key;
    enum Text key_text;
    enum Text action;

} Keybinding;

typedef struct KeybindingGroup {

    enum Text title;
    const Keybinding *bindings;
    unsigned int count;

} KeybindingGroup;

unsigned int keybinding_group_count(void);
const KeybindingGroup *keybinding_group(unsigned int index);
int keybindings_height(void);
void keybindings_render(SDL_Rect area);

#endif
