#include "peripherals.h"
#include "credits_panel.h"
#include "engine_internal.h"
#include "scene_handler.h"
#include "game_state_internal.h"
#include <stdbool.h>
#include <SDL2/SDL.h>

void process_peripherals(_Bool *window_running) {
    
    SDL_Event e;
    signed int queue_not_empty = SDL_PollEvent(&e);

    if (!queue_not_empty) {

        SDL_Event e_fake = {0};
        scene_input(&e_fake);

    }

    while (queue_not_empty) {
        
        const _Bool quits_on_escape = engine.has_program_been_initialized_with_ai_bypass || (engine.game->scene_state.scene == MAIN_MENU && !credits_panel_is_open());
        if (quits_on_escape && e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE) {
            *window_running = false;
            break;
        }
        
        if (e.type == SDL_QUIT) {
            *window_running = false;
            break;
        }

        if (engine.has_program_been_initialized_with_ai_bypass &&
            e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_SPACE) {
            engine.is_ai_bypass_disabled = !engine.is_ai_bypass_disabled;
            engine.render = (engine.render == ENABLED) ? DISABLED : ENABLED;
            SDL_RenderSetVSync(engine.renderer, engine.render == ENABLED);

        }

        
        scene_input(&e);

        queue_not_empty = SDL_PollEvent(&e);

    }

}
