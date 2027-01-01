// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "deletefiles.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace wakaba {

bool isRealDirectory(const QString &path)
{
    const QFileInfo info(path);
    return info.isDir() && !info.isSymLink();
}

bool deleteWhatIsAt(const QString &path)
{
    if (isRealDirectory(path))
        return QDir(path).removeRecursively();
    const QFileInfo info(path);
    return (!info.exists() && !info.isSymLink()) || QFile::remove(path);
}

} // namespace wakaba
