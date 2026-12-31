// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "startaddress.h"

#include "addressentry.h"

#include <algorithm>

namespace wakaba {

namespace {

// It is only shown, so that the kid can correct it.
constexpr qsizetype longestShown = 2000;

} // namespace

StartAddress startAddress(const QStringList &arguments)
{
    const QString text = arguments.join(u' ').trimmed();
    if (text.isEmpty())
        return {};
    if (const auto address = webAddress(text))
        return {.address = *address};
    QString shown = text.first(std::min(text.size(), longestShown));
    std::replace_if(
            shown.begin(), shown.end(),
            [](QChar c) { return c.category() == QChar::Other_Control; }, u' ');
    return {.notAnAddress = shown};
}

} // namespace wakaba
