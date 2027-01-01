// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QtGlobal>
#include <functional>

namespace wakaba {
using SaveCopyStep = std::function<void(qint64)>;
} // namespace wakaba
