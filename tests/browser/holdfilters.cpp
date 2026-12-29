// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// Test-only native stdio barrier. App integrity checks use direct file opens;
// these are the native component reads that used to race the first page.
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/syscall.h>
#include <unistd.h>

static int hold_filter(const char *path)
{
    const char *folder = getenv("WAKABA_TEST_FILTER_HOLD");
    if (!folder || !path || !strstr(path, "/lists/components/") || !strstr(path, "/list.txt"))
        return 0;
    char release[4096], held[4096];
    if (snprintf(release, sizeof(release), "%s/release", folder) >= (int)sizeof(release))
        _exit(90);
    if (access(release, F_OK) != 0) {
        const int events = inotify_init1(IN_CLOEXEC);
        if (events < 0 || inotify_add_watch(events, folder, IN_CREATE | IN_MOVED_TO) < 0)
            _exit(91);
        if (snprintf(held, sizeof(held), "%s/held.%ld.%ld", folder, (long)getpid(),
                     syscall(SYS_gettid))
            >= (int)sizeof(held))
            _exit(92);
        const int marker = open(held, O_CREAT | O_WRONLY | O_CLOEXEC, 0600);
        if (marker < 0)
            _exit(93);
        close(marker);
        while (access(release, F_OK) != 0) {
            char buffer[4096];
            if (read(events, buffer, sizeof(buffer)) < 0 && errno != EINTR)
                _exit(94);
        }
        close(events);
    }
    // Exercise native failure without changing the supplied, integrity-checked files.
    if (getenv("WAKABA_TEST_FILTER_FAIL")) {
        errno = ENOENT;
        return 1;
    }
    return 0;
}

static FILE *open_filter(const char *path, const char *mode, const char *symbol)
{
    auto original =
            reinterpret_cast<FILE *(*)(const char *, const char *)>(dlsym(RTLD_NEXT, symbol));
    if (hold_filter(path))
        return nullptr;
    return original(path, mode);
}

extern "C" FILE *fopen(const char *path, const char *mode)
{
    return open_filter(path, mode, "fopen");
}

extern "C" FILE *fopen64(const char *path, const char *mode)
{
    return open_filter(path, mode, "fopen64");
}
