#ifndef _WIN32

#include "platform.h"
#include <SDL2/SDL.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/futex.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
#include <stdbool.h>

extern char **environ;

static pid_t child_pid = -1;
static _Bool child_exited = false;

void platform_enter_base_directory(void) {

    char *base = SDL_GetBasePath();
    if (base == NULL) return;
    if (chdir(base) != 0) perror("chdir");
    SDL_free(base);

}

uint64_t platform_process_id(void) {

    return (uint64_t)getpid();

}

void platform_sleep_ms(unsigned int ms) {

    struct timespec ts = { (time_t)(ms / 1000), (long)(ms % 1000) * 1000000L };
    while (nanosleep(&ts, &ts) == -1 && errno == EINTR) {
    }

}

_Bool platform_file_exists(const char *path) {

    return access(path, F_OK) == 0;

}

_Bool platform_make_directory(const char *path) {

    return mkdir(path, 0755) == 0 || errno == EEXIST;

}

_Bool platform_replace_file(const char *from, const char *to) {

    return rename(from, to) == 0;

}

_Bool platform_set_environment(const char *name, const char *value) {

    return setenv(name, value, 1) == 0;

}

_Bool platform_local_time(time_t seconds, struct tm *out) {

    return localtime_r(&seconds, out) != NULL;

}

void platform_shared_memory_name(char *out, size_t size) {

    snprintf(out, size, "/battle_arena_%ld", (long)getpid());

}

void *platform_shared_memory_create(const char *name, size_t size) {

    shm_unlink(name);

    const int fd = shm_open(name, O_CREAT | O_EXCL | O_RDWR, 0600);
    if (fd == -1) {
        perror("shm_open");
        return NULL;
    }

    if (ftruncate(fd, (off_t)size) == -1) {
        perror("ftruncate");
        close(fd);
        shm_unlink(name);
        return NULL;
    }

    void *shared = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);

    if (shared == MAP_FAILED) {
        perror("mmap");
        shm_unlink(name);
        return NULL;
    }

    madvise(shared, size, MADV_HUGEPAGE);
    return shared;

}

void platform_shared_memory_release(void *base, size_t size) {

    if (munmap(base, size) != 0) perror("munmap");

}

void platform_shared_memory_unlink(const char *name) {

    shm_unlink(name);

}

void platform_wait_while_equal(const uint32_t *address, uint32_t seen, unsigned int timeout_ms) {

    struct timespec timeout = { (time_t)(timeout_ms / 1000), (long)(timeout_ms % 1000) * 1000000L };
    syscall(SYS_futex, address, FUTEX_WAIT, seen, &timeout, NULL, 0);

}

void platform_wake_all(uint32_t *address) {

    syscall(SYS_futex, address, FUTEX_WAKE, INT_MAX, NULL, NULL, 0);

}

_Bool platform_child_spawn(char *const argv[]) {

    const int status = posix_spawnp(&child_pid, argv[0], NULL, NULL, argv, environ);
    if (status != 0) {
        fprintf(stderr, "failed to start %s: %s\n", argv[0], strerror(status));
        child_pid = -1;
        return false;
    }
    child_exited = false;
    return true;

}

enum PlatformChildState platform_child_poll(void) {

    if (child_pid <= 0) return PLATFORM_CHILD_NONE;
    if (child_exited) return PLATFORM_CHILD_EXITED;

    int status = 0;
    const pid_t result = waitpid(child_pid, &status, WNOHANG);
    if (result == 0) return PLATFORM_CHILD_RUNNING;

    child_exited = true;
    if (result == child_pid && WIFEXITED(status)) fprintf(stderr, "python exited with code %d\n", WEXITSTATUS(status));
    if (result == child_pid && WIFSIGNALED(status)) fprintf(stderr, "python killed by signal %d\n", WTERMSIG(status));
    return PLATFORM_CHILD_EXITED;

}

void platform_child_terminate(void) {

    if (child_pid > 0 && !child_exited) kill(child_pid, SIGTERM);

}

void platform_child_kill(void) {

    if (child_pid <= 0 || child_exited) return;
    kill(child_pid, SIGKILL);
    waitpid(child_pid, NULL, 0);
    child_exited = true;

}

static void install_handler(int sig, void (*handler)(int), int flags) {

    struct sigaction action;
    memset(&action, 0, sizeof action);
    action.sa_handler = handler;
    action.sa_flags = flags;
    sigemptyset(&action.sa_mask);
    sigaction(sig, &action, NULL);

}

void platform_install_exit_handlers(void (*on_terminate)(int), void (*on_fatal)(int)) {

    install_handler(SIGINT, on_terminate, SA_RESTART);
    install_handler(SIGTERM, on_terminate, SA_RESTART);
    install_handler(SIGHUP, on_terminate, SA_RESTART);

    install_handler(SIGSEGV, on_fatal, SA_RESETHAND);
    install_handler(SIGBUS, on_fatal, SA_RESETHAND);
    install_handler(SIGFPE, on_fatal, SA_RESETHAND);
    install_handler(SIGILL, on_fatal, SA_RESETHAND);
    install_handler(SIGABRT, on_fatal, SA_RESETHAND);

}

void platform_exit_now(int code) {

    _exit(code);

}

#endif
