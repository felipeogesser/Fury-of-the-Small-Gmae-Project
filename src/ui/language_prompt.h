#ifndef LANGUAGE_PROMPT_H
#define LANGUAGE_PROMPT_H

#include <SDL2/SDL.h>

void language_prompt_reset(void);
_Bool language_prompt_is_open(void);
_Bool language_prompt_input(const SDL_Event *e);
void language_prompt_render(void);

#endif
