// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

class QString;

namespace wakaba {

// Links are not followed: what they point to isn't ours.
bool isRealDirectory(const QString &path);

// A file, or a directory with everything in it. Of a link only the link itself. Returns whether
// there is nothing at path any more.
bool deleteWhatIsAt(const QString &path);

} // namespace wakaba
