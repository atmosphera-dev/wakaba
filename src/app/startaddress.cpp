// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "startaddress.h"

#include "addressentry.h"

namespace wakaba {

std::optional<QUrl> startAddress(const QStringList &arguments)
{
    if (arguments.isEmpty())
        return QUrl();
    if (arguments.size() > 1)
        return std::nullopt;
    return webAddress(arguments.front());
}

} // namespace wakaba
