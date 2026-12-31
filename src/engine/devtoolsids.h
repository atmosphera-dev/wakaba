// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>

#include <algorithm>

// DevTools wants another number for each message. Everybody who sends some has a range, and
// knows the answers by it. ProtocolClient begins with 1.
namespace wakaba::devtools {

inline constexpr int beforeHistoryWalk = 1900000000;
inline constexpr int beforeScriptWatch = 2000000000;

// The number of the message that this one answers, or 0 when it is no answer. Most messages
// are for others, so it isn't taken apart for that.
inline int answeredId(const QByteArray &json)
{
    constexpr QByteArrayView start("{\"id\":");
    if (!json.startsWith(start))
        return 0;
    const qsizetype end = std::min(json.indexOf(','), json.size());
    return json.mid(start.size(), end - start.size()).toInt();
}

} // namespace wakaba::devtools
