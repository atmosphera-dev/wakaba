// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "startaddress.h"

#include "addressentry.h"

#include <algorithm>

namespace wakaba {

namespace {

// It is only shown, so that the kid can correct it.
constexpr qsizetype longestShown = 2000;

QString shownText(const QString &text)
{
    QString shown = text.first(std::min(text.size(), longestShown));
    std::replace_if(
            shown.begin(), shown.end(),
            [](QChar c) { return c.category() == QChar::Other_Control; }, u' ');
    return shown;
}

} // namespace

StartRequest startRequest(const QStringList &arguments)
{
    const QString text = arguments.join(u' ').trimmed();
    if (text.isEmpty() || webAddress(text))
        return {.text = text};
    return {.text = shownText(text), .notAnAddress = true};
}

StartAddress startAddressOf(const StartRequest &request)
{
    StartAddress start{.started = request.started};
    if (request.text.isEmpty())
        return start;
    const auto address = request.notAnAddress ? std::nullopt : webAddress(request.text);
    if (address)
        start.address = *address;
    else
        start.notAnAddress = shownText(request.text);
    return start;
}

StartAddress startAddress(const QStringList &arguments)
{
    return startAddressOf(startRequest(arguments));
}

} // namespace wakaba
