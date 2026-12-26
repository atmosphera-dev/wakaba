// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

namespace wakaba {

// Makes a harmless file name out of any text, for names that come from a site or are typed.
// The result
//   - names a file in the folder it is put in, never another folder,
//   - isn't hidden and isn't a name with a meaning of its own on Windows,
//   - shows all there is to it: nothing invisible, nothing that turns the direction of the
//     text around, no gap that pushes the ending out of sight,
//   - can be stored on the usual disks, also with a number added by numberedFileName(),
//   - is never empty.
// A safe name stays as it is.
QString safeFileName(const QString &name);

// "volcano.pdf" becomes "volcano (2).pdf". Number 0 leaves the name alone.
QString numberedFileName(const QString &name, int number);

} // namespace wakaba
