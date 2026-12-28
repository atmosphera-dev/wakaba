// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "privatefolder.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QTemporaryDir>

#include <chrono>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

const QString prefix = u"wakaba-"_s;
const QString lockName = u"lock"_s;

std::unique_ptr<QLockFile> lifecycleLock(const QString &parent)
{
    const auto owner = QFileInfo(QDir::homePath()).ownerId();
    auto lock = std::make_unique<QLockFile>(
            QDir(parent).filePath(u".wakaba-folders-%1.lock"_s.arg(owner)));
    lock->setStaleLockTime(0);
    return lock->tryLock() ? std::move(lock) : nullptr;
}

// A folder without a lock may belong to a program that is making it right now.
constexpr std::chrono::minutes makingTime{1};

std::unique_ptr<QLockFile> lockIn(const QString &folder)
{
    auto lock = std::make_unique<QLockFile>(QDir(folder).filePath(lockName));
    // The lock of a program that still runs never gets old.
    lock->setStaleLockTime(0);
    return lock;
}

} // namespace

PrivateFolder::PrivateFolder(const QString &parent)
{
    // Creation through initial lock acquisition and leftover removal are one lifecycle
    // operation. A paused creator cannot acquire a directory while cleanup deletes it.
    const auto lifecycle = lifecycleLock(parent);
    if (!lifecycle)
        return;
    // Made with a name nobody can guess, and readable for this user only.
    QTemporaryDir made(QDir(parent).filePath(prefix + u"XXXXXX"_s));
    if (!made.isValid())
        return;
    auto lock = lockIn(made.path());
    if (!lock->tryLock(0))
        return;
    made.setAutoRemove(false);
    m_path = made.path();
    m_lock = std::move(lock);
    removeLeftovers(parent);
}

PrivateFolder::~PrivateFolder()
{
    if (m_path.isEmpty())
        return;
    const auto lifecycle = lifecycleLock(QFileInfo(m_path).absolutePath());
    if (!lifecycle)
        return; // A later process finds this leftover once our per-folder lock is gone.
    m_lock->unlock();
    QDir(m_path).removeRecursively();
}

void PrivateFolder::removeLeftovers(const QString &parent) const
{
    const QFileInfo own(m_path);
    const QFileInfoList folders = QDir(parent).entryInfoList(
            {prefix + u"??????"_s}, QDir::Dirs | QDir::Hidden | QDir::NoSymLinks);
    for (const QFileInfo &folder : folders) {
        // Everybody can write to the usual place for temporary files.
        if (folder.fileName() == own.fileName() || folder.ownerId() != own.ownerId())
            continue;
        const QString path = folder.absoluteFilePath();
        const bool isNew =
                folder.lastModified().addDuration(makingTime) > QDateTime::currentDateTime();
        if (isNew && !QFileInfo::exists(QDir(path).filePath(lockName)))
            continue;
        if (const auto lock = lockIn(path); lock->tryLock(0)) {
            lock->unlock();
            QDir(path).removeRecursively();
        }
    }
}

} // namespace wakaba
