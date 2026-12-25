// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

namespace wakaba {

// Changes to the text of a style attribute. Everything they don't mean to change,
// including spaces, comments and mistakes, stays exactly as written.

// Sets one property so that it wins over everything else in the text.
QString withStyle(const QString &text, const QString &property, const QString &value);

// Takes back withStyle in a text that was changed by others since: the property gets
// what it has in original, or goes away.
QString withStyleFrom(const QString &original, const QString &text, const QString &property);

} // namespace wakaba
