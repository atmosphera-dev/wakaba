// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "startaddress.h"

#include "addressentry.h"

#include <algorithm>

namespace wakaba {

using namespace Qt::StringLiterals;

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
    StartRequest request;
    qsizetype next = 0;
    for (; next < arguments.size(); ++next) {
        if (arguments.at(next) == "--new-window"_L1)
            request.newWindow = true;
        else if (arguments.at(next) == "--place"_L1 && next + 1 < arguments.size())
            request.place = arguments.at(++next);
        else
            break;
    }
    const StartRequest shown = requestFor(arguments.sliced(next).join(u' '));
    request.text = shown.text;
    request.notAnAddress = shown.notAnAddress;
    return request;
}

StartRequest requestFor(const QString &text)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty() || webAddress(trimmed))
        return {.text = trimmed};
    return {.text = shownText(trimmed), .notAnAddress = true};
}

QStringList argumentsFor(const StartRequest &request)
{
    QStringList arguments;
    if (!request.place.isEmpty())
        arguments << u"--place"_s << request.place;
    if (request.newWindow)
        arguments << u"--new-window"_s;
    // The space keeps a text from being an option. It is taken away again.
    if (!request.text.isEmpty())
        arguments << (request.text.startsWith(u'-') ? u' ' + request.text : request.text);
    return arguments;
}

StartAddress startAddressOf(const StartRequest &request)
{
    StartAddress start{
            .started = request.started, .place = request.place, .newWindow = request.newWindow};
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
