#ifdef _WIN32

#include "platform.h"
#include <SDL2/SDL.h>
#include <windows.h>
#include <direct.h>
#include <errno.h>
#include <io.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

#define COMMAND_LINE_SIZE 4096
#define WAIT_YIELDS 64
#define KILL_WAIT_MS 2000
#define STILL_RUNNING 259

static HANDLE mapping = NULL;
static HANDLE child = NULL;
static HANDLE child_job = NULL;
static _Bool child_exited = false;
static void (*terminate_callback)(int) = NULL;

void platform_enter_base_directory(void) {

    char *base = SDL_GetBasePath();
    if (base == NULL) return;
    if (!SetCurrentDirectoryA(base)) fprintf(stderr, "could not enter %s\n", base);
    SDL_free(base);

}

uint64_t platform_process_id(void) {

    return (uint64_t)GetCurrentProcessId();

}

void platform_sleep_ms(unsigned int ms) {

    Sleep(ms);

}

_Bool platform_file_exists(const char *path) {

    return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;

}

_Bool platform_make_directory(const char *path) {

    return _mkdir(path) == 0 || errno == EEXIST;

}

_Bool platform_replace_file(const char *from, const char *to) {

    return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;

}

_Bool platform_set_environment(const char *name, const char *value) {

    return _putenv_s(name, value) == 0;

}

_Bool platform_local_time(time_t seconds, struct tm *out) {

    return localtime_s(out, &seconds) == 0;

}

void platform_shared_memory_name(char *out, size_t size) {

    snprintf(out, size, "battle_arena_%lu", (unsigned long)GetCurrentProcessId());

}

void *platform_shared_memory_create(const char *name, size_t size) {

    const DWORD high = (DWORD)((uint64_t)size >> 32);
    const DWORD low = (DWORD)((uint64_t)size & 0xFFFFFFFFu);
    mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, high, low, name);
    if (mapping == NULL) {
        fprintf(stderr, "CreateFileMapping failed: %lu\n", (unsigned long)GetLastError());
        return NULL;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        fprintf(stderr, "shared memory %s already exists\n", name);
        CloseHandle(mapping);
        mapping = NULL;
        return NULL;
    }

    void *shared = MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, size);
    if (shared == NULL) {
        fprintf(stderr, "MapViewOfFile failed: %lu\n", (unsigned long)GetLastError());
        CloseHandle(mapping);
        mapping = NULL;
    }
    return shared;

}

void platform_shared_memory_release(void *base, size_t size) {

    (void)size;
    UnmapViewOfFile(base);
    if (mapping != NULL) CloseHandle(mapping);
    mapping = NULL;

}

void platform_shared_memory_unlink(const char *name) {

    (void)name;

}

void platform_wait_while_equal(const uint32_t *address, uint32_t seen, unsigned int timeout_ms) {

    for (unsigned int i = 0; i < WAIT_YIELDS; i++) {
        if (__atomic_load_n(address, __ATOMIC_ACQUIRE) != seen) return;
        SwitchToThread();
    }

    const ULONGLONG deadline = GetTickCount64() + timeout_ms;
    while (__atomic_load_n(address, __ATOMIC_ACQUIRE) == seen && GetTickCount64() < deadline) Sleep(1);

}

void platform_wake_all(uint32_t *address) {

    (void)address;

}

static _Bool append_argument(char *line, size_t size, size_t *used, const char *argument) {

    const int written = snprintf(line + *used, size - *used, "%s\"%s\"", *used > 0 ? " " : "", argument);
    if (written < 0 || (size_t)written >= size - *used) return false;
    *used += (size_t)written;
    return true;

}

static HANDLE kill_on_close_job(void) {

    HANDLE job = CreateJobObjectA(NULL, NULL);
    if (job == NULL) return NULL;

    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits;
    memset(&limits, 0, sizeof limits);
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits);
    return job;

}

_Bool platform_child_spawn(char *const argv[]) {

    char line[COMMAND_LINE_SIZE] = {0};
    size_t used = 0;
    for (unsigned int i = 0; argv[i] != NULL; i++) {
        if (!append_argument(line, sizeof line, &used, argv[i])) {
            fprintf(stderr, "command line too long\n");
            return false;
        }
    }

    STARTUPINFOA startup;
    PROCESS_INFORMATION process;
    memset(&startup, 0, sizeof startup);
    memset(&process, 0, sizeof process);
    startup.cb = sizeof startup;

    if (!CreateProcessA(NULL, line, NULL, NULL, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL, NULL, &startup, &process)) {
        fprintf(stderr, "failed to start %s: %lu\n", argv[0], (unsigned long)GetLastError());
        return false;
    }

    child_job = kill_on_close_job();
    if (child_job != NULL) AssignProcessToJobObject(child_job, process.hProcess);
    ResumeThread(process.hThread);
    CloseHandle(process.hThread);

    child = process.hProcess;
    child_exited = false;
    return true;

}

enum PlatformChildState platform_child_poll(void) {

    if (child == NULL) return PLATFORM_CHILD_NONE;
    if (child_exited) return PLATFORM_CHILD_EXITED;
    if (WaitForSingleObject(child, 0) == WAIT_TIMEOUT) return PLATFORM_CHILD_RUNNING;

    DWORD code = 0;
    if (GetExitCodeProcess(child, &code) && code != STILL_RUNNING) fprintf(stderr, "python exited with code %lu\n", (unsigned long)code);
    child_exited = true;
    return PLATFORM_CHILD_EXITED;

}

void platform_child_terminate(void) {

    if (child != NULL && !child_exited) TerminateProcess(child, 1);

}

void platform_child_kill(void) {

    if (child == NULL || child_exited) return;
    TerminateProcess(child, 1);
    WaitForSingleObject(child, KILL_WAIT_MS);
    child_exited = true;

}

static BOOL WINAPI console_handler(DWORD event) {

    if (terminate_callback == NULL) return FALSE;
    if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT && event != CTRL_CLOSE_EVENT) return FALSE;
    terminate_callback(SIGINT);
    return TRUE;

}

void platform_install_exit_handlers(void (*on_terminate)(int), void (*on_fatal)(int)) {

    terminate_callback = on_terminate;
    SetConsoleCtrlHandler(console_handler, TRUE);

    signal(SIGSEGV, on_fatal);
    signal(SIGFPE, on_fatal);
    signal(SIGILL, on_fatal);
    signal(SIGABRT, on_fatal);

}

void platform_exit_now(int code) {

    _exit(code);

}

#endif
