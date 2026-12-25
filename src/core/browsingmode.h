// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

namespace wakaba {

enum class BrowsingMode {
    NoProfile,
    Guest,
    PasswordProfile,
};

// Whether anything (cookies, history, storage) is kept from one page to the next.
bool hasSession(BrowsingMode mode);

// Whether that session is stored on disk rather than only in memory.
bool writesToDisk(BrowsingMode mode);

} // namespace wakaba
