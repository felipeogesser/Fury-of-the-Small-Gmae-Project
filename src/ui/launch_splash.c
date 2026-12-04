#include "launch_splash.h"
#include "audio.h"
#include "engine_cleanup.h"
#include "engine_internal.h"
#include <SDL2/SDL.h>
#include <stdbool.h>

#define LAUNCH_SPLASH_MIN_MS 2500u
#define LAUNCH_SPLASH_FRAME_MS 16u

static void drain_events(void) {

    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) engine.window_running = false;
    }

}

static void present_black(void) {

    SDL_SetRenderDrawColor(engine.renderer, 0, 0, 0, 255);
    SDL_RenderClear(engine.renderer);
    SDL_RenderPresent(engine.renderer);

}

void launch_splash_run(void) {

    audio_play(SOUND_LAUNCH);
    const Uint32 start = SDL_GetTicks();

    while (engine.window_running && !engine_cleanup_shutdown_requested()) {

        drain_events();
        const _Bool has_waited = SDL_GetTicks() - start >= LAUNCH_SPLASH_MIN_MS;
        if (has_waited && !audio_is_playing(SOUND_LAUNCH)) return;
        present_black();
        SDL_Delay(LAUNCH_SPLASH_FRAME_MS);

    }

}
