// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QString>

namespace wakaba {

// The filter lists come in a folder with a B2SUMS of everything in it; see
// tools/fetch_deps.py. The program knows the SHA-256 of that file from its build, as hex.

// Returns the folder with the data for the engine, or nothing when it is not there, is of
// another version, or any of its data is missing or damaged. Reads all of the data.
QString usableLists(const QString &folder, const QByteArray &checksum);

// The same check beside the actual executable, not beside a launcher symlink.
QString usableListsBeside(const QString &program, const QByteArray &checksum);

} // namespace wakaba
