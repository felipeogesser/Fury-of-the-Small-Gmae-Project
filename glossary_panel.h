#ifndef GLOSSARY_PANEL_H
#define GLOSSARY_PANEL_H

#include <SDL2/SDL.h>

void glossary_panel_reset(void);
_Bool glossary_panel_input(const SDL_Event *e);
void glossary_panel_render(void);

#endif
