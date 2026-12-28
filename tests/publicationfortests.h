// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <atomic>
#include <cerrno>
#include <cstring>
#include <sys/syscall.h>
#include <unistd.h>

// Force only the original source across a filesystem boundary. Destination-side
// probes/hidden publication still use real kernel operations.
inline std::atomic_bool forcePublicationCopy = false;
inline std::atomic_bool forbidPublicationPrimitives = false;
extern "C" int renameat2(int fromDirectory, const char *from, int toDirectory, const char *to,
                         unsigned int flags) noexcept
{
    if (forbidPublicationPrimitives) {
        errno = EOPNOTSUPP;
        return -1;
    }
    if (forcePublicationCopy && std::strcmp(from, ".download.part") == 0) {
        errno = EXDEV;
        return -1;
    }
    return int(::syscall(SYS_renameat2, fromDirectory, from, toDirectory, to, flags));
}
extern "C" int linkat(int fromDirectory, const char *from, int toDirectory, const char *to,
                      int flags) noexcept
{
    if (forbidPublicationPrimitives) {
        errno = EOPNOTSUPP;
        return -1;
    }
    if (forcePublicationCopy && std::strcmp(from, ".download.part") == 0) {
        errno = EXDEV;
        return -1;
    }
    return int(::syscall(SYS_linkat, fromDirectory, from, toDirectory, to, flags));
}
