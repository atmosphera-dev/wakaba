// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "saveproblem.h"

#include <QCoreApplication>

namespace wakaba {

QString describe(SaveProblem problem)
{
    const auto text = [](const char *sentence) {
        return QCoreApplication::translate("SaveProblem", sentence);
    };
    switch (problem) {
    case SaveProblem::DiskFull:
        return text(QT_TRANSLATE_NOOP("SaveProblem", "The disk is full."));
    case SaveProblem::NotAllowed:
        return text(QT_TRANSLATE_NOOP("SaveProblem", "You may not save in this folder."));
    case SaveProblem::FolderGone:
        return text(QT_TRANSLATE_NOOP("SaveProblem", "The folder is gone."));
    case SaveProblem::NameTooLong:
        return text(QT_TRANSLATE_NOOP("SaveProblem", "The name is too long for this disk."));
    case SaveProblem::FileTooLarge:
        return text(QT_TRANSLATE_NOOP("SaveProblem", "The file is too large for this disk."));
    case SaveProblem::ConnectionLost:
        return text(QT_TRANSLATE_NOOP("SaveProblem", "The connection was lost."));
    case SaveProblem::SiteFailed:
        return text(QT_TRANSLATE_NOOP("SaveProblem", "The site did not send the file."));
    case SaveProblem::PageGone:
        return text(QT_TRANSLATE_NOOP("SaveProblem", "The page ended before the file was here."));
    case SaveProblem::Other:
        break;
    }
    return text(QT_TRANSLATE_NOOP("SaveProblem", "Something went wrong while saving."));
}

} // namespace wakaba
