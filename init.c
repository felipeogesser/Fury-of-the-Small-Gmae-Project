#include "init.h"
#include "platform.h"
#include "audio.h"
#include "baking.h"
#include "engine.h"
#include "engine_cleanup.h"
#include "engine_internal.h"
#include "game_clock.h"
#include "game_settings.h"
#include "game_state.h"
#include "mailroom.h"
#include "memory_arena.h"
#include "python_process.h"
#include "rng.h"
#include "save.h"
#include "ui.h"
#include "shared_memory_control.h"
#include "window.h"
#include <SDL2/SDL.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

static void stop_because_ai_failed(void) {

    fprintf(stderr, "python agent failed to start\n");
    if (!engine.has_program_been_initialized_with_ai_bypass) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Fury of the Small",
            "The game AI could not start. Reinstall the game, or if you built it from source, run the installer in the install folder again.\n\n"
            "A IA do jogo não pôde iniciar. Reinstale o jogo ou, se você compilou o código, rode o instalador da pasta install novamente.",
            NULL);
    }
    exit(EXIT_FAILURE);

}

void init(_Bool is_ai_bypass_disabled) {

    engine_init(is_ai_bypass_disabled);
    save_load();
    game_settings_load();
    game_clock_init();
    rng_init();
    memory_arena_init();
    engine_cleanup_install();
    data_baking_shared_memory();
    PythonProcessConfig python_config = {
        .frozen_agent_path = PLATFORM_FROZEN_AGENT,
        .python_path = PLATFORM_SOURCE_PYTHON,
        .script_path = "python/agent.py",
        .checkpoint_path = "checkpoints/latest.pt",
        .shared_name = memory_arena_shared_name(),
        .is_training = engine.has_program_been_initialized_with_ai_bypass
    };
    if (!python_process_spawn(&python_config)) stop_because_ai_failed();
    create_window();
    audio_init();
    game_settings_apply_all();
    ui_init(engine.renderer);
    data_baking_assets();
    init_game_state();
    mailroom_init();
    enum PythonReadyResult ready = python_process_wait_ready(shared_memory_control_base_ptr, 30000);
    if (ready != PYTHON_READY) stop_because_ai_failed();
    memory_arena_unlink_name();

}