// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "privatedirectory.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QScopeGuard>

#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace wakaba {

namespace {

QString checkedDirectory(const QString &path, bool create)
{
    if (path.isEmpty())
        return {};
    QString existing = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    QStringList missing;
    while (create && !QFileInfo::exists(existing) && existing != QDir::rootPath()) {
        missing.prepend(QFileInfo(existing).fileName());
        existing = QFileInfo(existing).absolutePath();
    }
    const QString base = QFileInfo(existing).canonicalFilePath();
    if (base.isEmpty())
        return {};
    const QString canonical = missing.isEmpty() ? base : QDir(base).filePath(missing.join(u'/'));
    if (canonical.isEmpty() || canonical == QDir::rootPath())
        return {};
    // Only the way there: a folder on it may be closed for reading.
    int directory = ::open("/", O_PATH | O_DIRECTORY | O_CLOEXEC);
    if (directory < 0)
        return {};
    const auto close = qScopeGuard([&] { ::close(directory); });
    struct stat info{};
    bool privateParent = false;
    const auto parts = canonical.split(u'/', Qt::SkipEmptyParts);
    for (qsizetype part = -1; part < parts.size(); ++part) {
        if (part >= 0) {
            const QByteArray name = QFile::encodeName(parts.at(part));
            if (create && ::mkdirat(directory, name.constData(), 0700) != 0 && errno != EEXIST)
                return {};
            const int child = ::openat(directory, name.constData(),
                                       O_PATH | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            if (child < 0)
                return {};
            ::close(directory);
            directory = child;
        }
        if (::fstat(directory, &info) != 0 || !S_ISDIR(info.st_mode)
            || (info.st_uid != ::geteuid() && info.st_uid != 0))
            return {};
        // A sticky shared parent cannot rename this user's owned child. Below
        // an owner-only ancestor, other users cannot reach even a group-writable child.
        if (!privateParent && (info.st_mode & 0022) && !(info.st_mode & S_ISVTX))
            return {};
        privateParent |= info.st_uid == ::geteuid() && !(info.st_mode & 0077);
    }
    if (info.st_uid != ::geteuid())
        return {};
    if (create) {
        const int own = ::openat(directory, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (own < 0)
            return {};
        const bool onlyOurs = ::fchmod(own, 0700) == 0;
        ::close(own);
        if (!onlyOurs)
            return {};
    }
    return canonical;
}

} // namespace

QString privateDirectory(const QString &path)
{
    return checkedDirectory(path, true);
}

bool isPrivateDirectory(const QString &path)
{
    return !checkedDirectory(path, false).isEmpty();
}

} // namespace wakaba
