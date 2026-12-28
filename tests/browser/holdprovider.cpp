// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// Independent provider barriers; the original filter-read barrier stays unchanged.
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace {

bool selectedProvider(const char *path)
{
    const char *provider = getenv("WAKABA_TEST_PROVIDER");
    if (!provider || !path)
        return false;
    const struct
    {
        const char *name;
        const char *file;
    } providers[] = {{"resources", "/lists/resources/"},
                     {"catalog", "/lists/catalog/"},
                     {"filters", "/list.txt"},
                     {"local", "/query-filter.json"}};
    for (const auto &entry : providers) {
        if (!strcmp(provider, entry.name))
            return strstr(path, "/lists/") && strstr(path, entry.file);
    }
    return false;
}

void holdProvider(const char *path)
{
    const char *folder = getenv("WAKABA_TEST_PROVIDER_HOLD");
    if (!folder || !selectedProvider(path))
        return;
    char release[4096], held[4096];
    if (snprintf(release, sizeof(release), "%s/release", folder) >= int(sizeof(release)))
        _exit(90);
    const int events = inotify_init1(IN_CLOEXEC);
    if (events < 0 || inotify_add_watch(events, folder, IN_CREATE | IN_MOVED_TO) < 0)
        _exit(91);
    if (snprintf(held, sizeof(held), "%s/held.%ld.%ld", folder, long(getpid()), syscall(SYS_gettid))
        >= int(sizeof(held)))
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

FILE *openProvider(const char *path, const char *mode, const char *symbol)
{
    const auto original =
            reinterpret_cast<FILE *(*)(const char *, const char *)>(dlsym(RTLD_NEXT, symbol));
    holdProvider(path);
    return original(path, mode);
}

} // namespace

extern "C" FILE *fopen(const char *path, const char *mode)
{
    return openProvider(path, mode, "fopen");
}

extern "C" FILE *fopen64(const char *path, const char *mode)
{
    return openProvider(path, mode, "fopen64");
}
