// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>
#include <QStringList>

namespace wakaba {

// The folders offered for saving, the one for downloads first. That one may not exist yet;
// the others are left out when they don't exist or can't be written to.
QStringList usualSaveFolders();

// A path as the user knows it: "~/Downloads" for "/home/kid/Downloads".
QString shownPath(const QString &path, const QString &home);

} // namespace wakaba
