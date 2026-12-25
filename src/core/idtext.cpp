// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "idtext.h"

namespace wakaba {

QString idToText(const QUuid &id)
{
    return id.toString(QUuid::WithoutBraces);
}

std::optional<QUuid> idFromText(const QString &text)
{
    const QUuid id = QUuid::fromString(text);
    // Reading ids is lenient, so compare to refuse other spellings.
    return !id.isNull() && idToText(id) == text ? std::optional(id) : std::nullopt;
}

} // namespace wakaba
