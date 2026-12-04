#ifndef PLATFORM_H
#define PLATFORM_H

#include <stddef.h>
#include <stdint.h>
#include <time.h>

#ifdef _WIN32
#define PLATFORM_SOURCE_PYTHON "deps/python/python.exe"
#define PLATFORM_PYTHON_FLAGS "-E", "-s",
#define PLATFORM_FROZEN_AGENT "ai/agent.exe"
#else
#define PLATFORM_SOURCE_PYTHON ".venv/bin/python"
#define PLATFORM_PYTHON_FLAGS
#define PLATFORM_FROZEN_AGENT "ai/agent"
#endif

enum PlatformChildState {
    PLATFORM_CHILD_NONE,
    PLATFORM_CHILD_RUNNING,
    PLATFORM_CHILD_EXITED
};

void platform_enter_base_directory(void);
uint64_t platform_process_id(void);
void platform_sleep_ms(unsigned int ms);
_Bool platform_file_exists(const char *path);
_Bool platform_make_directory(const char *path);
_Bool platform_replace_file(const char *from, const char *to);
_Bool platform_set_environment(const char *name, const char *value);
_Bool platform_local_time(time_t seconds, struct tm *out);

void platform_shared_memory_name(char *out, size_t size);
void *platform_shared_memory_create(const char *name, size_t size);
void platform_shared_memory_release(void *base, size_t size);
void platform_shared_memory_unlink(const char *name);

void platform_wait_while_equal(const uint32_t *address, uint32_t seen, unsigned int timeout_ms);
void platform_wake_all(uint32_t *address);

_Bool platform_child_spawn(char *const argv[]);
enum PlatformChildState platform_child_poll(void);
void platform_child_terminate(void);
void platform_child_kill(void);

void platform_install_exit_handlers(void (*on_terminate)(int), void (*on_fatal)(int));
void platform_exit_now(int code);

#endif
