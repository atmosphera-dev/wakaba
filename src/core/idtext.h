// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>
#include <QUuid>

#include <optional>

namespace wakaba {

// How ids are written in files and in the names of files.
QString idToText(const QUuid &id);

// Returns nothing for the null id and for every other spelling of an id.
std::optional<QUuid> idFromText(const QString &text);

} // namespace wakaba
