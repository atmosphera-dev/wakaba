// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "browsingmode.h"

namespace wakaba {

bool hasSession(BrowsingMode mode)
{
    return mode != BrowsingMode::NoProfile;
}

bool writesToDisk(BrowsingMode mode)
{
    return mode == BrowsingMode::PasswordProfile;
}

} // namespace wakaba
