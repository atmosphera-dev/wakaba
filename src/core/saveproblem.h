// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

namespace wakaba {

// Why a file could not be saved.
enum class SaveProblem {
    DiskFull,
    NotAllowed,
    FolderGone,
    NameTooLong,
    FileTooLarge,
    ConnectionLost,
    SiteFailed,
    PageGone,
    Other,
};

// In a sentence for the user.
QString describe(SaveProblem problem);

} // namespace wakaba
