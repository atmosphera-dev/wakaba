// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

namespace wakaba {

// Creates a user-only directory and returns its canonical path. Empty if its
// ownership or accessible parent directories would let another user replace it.
QString privateDirectory(const QString &path);
// Read-only: neither creates directories nor changes any permissions.
bool isPrivateDirectory(const QString &path);

} // namespace wakaba
