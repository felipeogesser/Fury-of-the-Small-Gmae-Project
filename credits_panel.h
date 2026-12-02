#ifndef CREDITS_PANEL_H
#define CREDITS_PANEL_H

#include <SDL2/SDL.h>

void credits_panel_reset(void);
void credits_panel_open(void);
_Bool credits_panel_is_open(void);
_Bool credits_panel_input(const SDL_Event *e);
void credits_panel_render(void);

#endif
