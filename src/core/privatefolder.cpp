// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "privatefolder.h"

#include "privatedirectory.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QTemporaryDir>
#include <QStandardPaths>

#include <chrono>
#include <unistd.h>
#include <sys/stat.h>

namespace wakaba {

using namespace Qt::StringLiterals;

QString privateFolderLockPath(const QString &parent)
{
    QString root;
    const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (!runtime.isEmpty())
        root = privateDirectory(QDir(runtime).filePath(u"wakaba/lifecycle"_s));
    if (root.isEmpty())
        root = privateDirectory(
                QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation))
                        .filePath(u"lifecycle"_s));
    if (root.isEmpty())
        return {};
    const QString canonical = QFileInfo(parent).canonicalFilePath();
    const QByteArray identity =
            (canonical.isEmpty() ? QDir(parent).absolutePath() : canonical).toUtf8();
    const auto hash = QCryptographicHash::hash(identity, QCryptographicHash::Sha256).toHex();
    return QDir(root).filePath(QString::fromLatin1(hash) + u".lock"_s);
}

namespace {

const QString prefix = u"wakaba-"_s;
const QString lockName = u"lock"_s;

std::unique_ptr<QLockFile> lifecycleLock(const QString &parent)
{
    const QString path = privateFolderLockPath(parent);
    if (path.isEmpty())
        return nullptr;
    auto lock = std::make_unique<QLockFile>(path);
    lock->setStaleLockTime(0);
    return lock->tryLock(250) ? std::move(lock) : nullptr;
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

// Only certain while the lock of the folder is held: until then its owner can still mark it.
bool isKept(const QString &path)
{
    struct stat info{};
    return QFileInfo::exists(QDir(path).filePath(u".kept"_s))
            || (::lstat(QFile::encodeName(path).constData(), &info) == 0
                && (info.st_mode & S_ISVTX));
}

// Everything but the lock.
void removeContents(const QString &path)
{
    const QFileInfoList entries = QDir(path).entryInfoList(QDir::AllEntries | QDir::Hidden
                                                           | QDir::System | QDir::NoDotAndDotDot);
    for (const QFileInfo &entry : entries) {
        if (entry.fileName() == lockName)
            continue;
        if (entry.isDir() && !entry.isSymLink())
            QDir(entry.absoluteFilePath()).removeRecursively();
        else
            QFile::remove(entry.absoluteFilePath());
    }
}

} // namespace

PrivateFolder::PrivateFolder(const QString &parent, bool retainable, Cleanup cleanup)
{
    // Creation through initial lock acquisition and leftover removal are one lifecycle
    // operation. A paused creator cannot acquire a directory while cleanup deletes it.
    const auto lifecycle = lifecycleLock(parent);
    // Made with a name nobody can guess, and readable for this user only.
    QTemporaryDir made(QDir(parent).filePath(prefix + u"XXXXXX"_s));
    if (!made.isValid())
        return;
    auto lock = lockIn(made.path());
    if (!lock->tryLock(0))
        return;
    if (retainable) {
        // Reserve the marker's inode before downloading, not after a disk fills.
        QFile reserve(made.filePath(u".retain"_s));
        if (!reserve.open(QIODevice::WriteOnly | QIODevice::NewOnly))
            return;
    }
    made.setAutoRemove(false);
    m_path = made.path();
    m_lock = std::move(lock);
    if (lifecycle && cleanup == Cleanup::OnCreation)
        removeLeftovers(parent, m_path);
}

PrivateFolder::~PrivateFolder()
{
    if (m_path.isEmpty())
        return;
    if (m_kept)
        return;
    // Whoever cleans up at the same time removes the same.
    m_lock->unlock();
    QDir(m_path).removeRecursively();
}

bool PrivateFolder::keep()
{
    m_kept = true; // Never destroy the complete file if recording its intent hits an I/O error.
    const QString reserved = QDir(m_path).filePath(u".retain"_s);
    const QString marker = QDir(m_path).filePath(u".kept"_s);
    // Both are in the same private directory. This changes no data allocation.
    if (QFile::rename(reserved, marker))
        return true;
    // A mode bit needs no new directory entry or inode, and the cache directory
    // is ours. It also works if directory write permission prevented the rename.
    return ::chmod(QFile::encodeName(m_path).constData(), 01700) == 0;
}

void PrivateFolder::clean(const QString &parent)
{
    const auto lifecycle = lifecycleLock(parent);
    if (lifecycle)
        removeLeftovers(parent);
}

void PrivateFolder::removeLeftovers(const QString &parent, const QString &ownPath)
{
    const QFileInfo own(ownPath);
    const QFileInfoList folders = QDir(parent).entryInfoList(
            {prefix + u"??????"_s}, QDir::Dirs | QDir::Hidden | QDir::NoSymLinks);
    for (const QFileInfo &folder : folders) {
        // Everybody can write to the usual place for temporary files.
        if (folder.fileName() == own.fileName() || folder.ownerId() != ::geteuid())
            continue;
        const QString path = folder.absoluteFilePath();
        const bool isNew =
                folder.lastModified().addDuration(makingTime) > QDateTime::currentDateTime();
        if (isNew && !QFileInfo::exists(QDir(path).filePath(lockName)))
            continue;
        if (const auto lock = lockIn(path); lock->tryLock(0) && !isKept(path)) {
            removeContents(path);
            lock->unlock();
            // Fails when a program that was slow to make the folder has just locked it.
            QDir().rmdir(path);
        }
    }
}

} // namespace wakaba
