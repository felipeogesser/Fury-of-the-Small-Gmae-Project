#include "python_process.h"
#include "engine_cleanup.h"
#include "platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>

_Bool python_process_spawn(const PythonProcessConfig *config) {

    const char *shm_name = config->shared_name;
    if (shm_name[0] == '/') shm_name++;
    const char *mode = config->is_training ? "train" : "play";

    char *frozen_argv[] = {
        (char *)config->frozen_agent_path,
        "--shm", (char *)shm_name,
        "--mode", (char *)mode,
        "--checkpoint", (char *)config->checkpoint_path,
        NULL
    };

    char *script_argv[] = {
        (char *)config->python_path,
        PLATFORM_PYTHON_FLAGS
        (char *)config->script_path,
        "--shm", (char *)shm_name,
        "--mode", (char *)mode,
        "--checkpoint", (char *)config->checkpoint_path,
        NULL
    };

    const _Bool is_frozen = platform_file_exists(config->frozen_agent_path);
    return platform_child_spawn(is_frozen ? frozen_argv : script_argv);

}

_Bool python_process_is_alive(void) {

    return platform_child_poll() == PLATFORM_CHILD_RUNNING;

}

enum PythonReadyResult python_process_wait_ready(const SharedMemoryControl *control, unsigned int timeout_ms) {

    for (unsigned int waited = 0; waited < timeout_ms; waited += 10) {

        if (shared_memory_control_is_python_ready(control)) return PYTHON_READY;
        if (!python_process_is_alive()) return PYTHON_DIED;
        if (engine_cleanup_shutdown_requested()) return PYTHON_READY_TIMEOUT;

        platform_sleep_ms(10);

    }

    return PYTHON_READY_TIMEOUT;

}

static _Bool wait_for_exit(unsigned int timeout_ms) {

    for (unsigned int waited = 0; waited < timeout_ms; waited += 10) {
        if (!python_process_is_alive()) return true;
        platform_sleep_ms(10);
    }
    return !python_process_is_alive();

}

void python_process_stop(SharedMemoryControl *control, unsigned int timeout_ms) {

    if (control != NULL) shared_memory_control_shutdown(control);
    if (wait_for_exit(timeout_ms)) return;

    platform_child_terminate();
    if (wait_for_exit(1000)) return;

    platform_child_kill();

}
