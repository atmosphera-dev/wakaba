// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "savefolders.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace wakaba {

QStringList usualSaveFolders()
{
    QStringList folders{QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)};
    for (const auto place : {QStandardPaths::DocumentsLocation, QStandardPaths::DesktopLocation,
                             QStandardPaths::PicturesLocation, QStandardPaths::MusicLocation,
                             QStandardPaths::MoviesLocation}) {
        const QString folder = QStandardPaths::writableLocation(place);
        const QFileInfo info(folder);
        // Systems without such a folder name the home directory instead.
        if (info.isDir() && info.isWritable() && folder != QDir::homePath()
            && !folders.contains(folder))
            folders << folder;
    }
    return folders;
}

QString shownPath(const QString &path, const QString &home)
{
    if (path == home)
        return QStringLiteral("~");
    if (!home.isEmpty() && path.startsWith(home + u'/'))
        return u'~' + path.sliced(home.size());
    return path;
}

} // namespace wakaba
