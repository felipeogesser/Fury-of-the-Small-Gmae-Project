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
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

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
        .python_path = PLATFORM_VENV_PYTHON,
        .script_path = "python/agent.py",
        .checkpoint_path = "checkpoints/latest.pt",
        .shared_name = memory_arena_shared_name(),
        .is_training = engine.has_program_been_initialized_with_ai_bypass
    };
    python_process_spawn(&python_config);
    create_window();
    audio_init();
    game_settings_apply_all();
    ui_init(engine.renderer);
    data_baking_assets();
    init_game_state();
    mailroom_init();
    enum PythonReadyResult ready = python_process_wait_ready(shared_memory_control_base_ptr, 30000);
    if (ready != PYTHON_READY) {
        fprintf(stderr, "python agent failed to start\n");
        exit(EXIT_FAILURE);
    }
    memory_arena_unlink_name();

}