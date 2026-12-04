#include "engine_cleanup.h"
#include "memory_arena.h"
#include "platform.h"
#include "python_process.h"
#include "shared_memory_control.h"
#include <signal.h>
#include <stdlib.h>
#include <stdbool.h>

static volatile sig_atomic_t termination_signal_count = 0;
static _Bool cleanup_done = false;

void engine_cleanup_run(void) {

    if (cleanup_done) return;
    cleanup_done = true;

    python_process_stop(shared_memory_control_base_ptr, 5000);

    shared_memory_control_base_ptr = NULL;
    battalion_table_span_base_ptr = NULL;
    order_buffer_base_ptr = NULL;

    memory_arena_unlink_name();
    memory_arena_free();

}

_Bool engine_cleanup_shutdown_requested(void) {

    return termination_signal_count > 0;

}

static void handle_termination_signal(int sig) {

    termination_signal_count++;

    if (termination_signal_count >= 2) {

        platform_child_kill();
        memory_arena_unlink_name();
        platform_exit_now(128 + sig);

    }

}

static void handle_fatal_signal(int sig) {

    platform_child_kill();
    memory_arena_unlink_name();

    signal(sig, SIG_DFL);
    raise(sig);

}

void engine_cleanup_install(void) {

    atexit(engine_cleanup_run);
    platform_install_exit_handlers(handle_termination_signal, handle_fatal_signal);

}
