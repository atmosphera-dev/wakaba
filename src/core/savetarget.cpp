// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "savetarget.h"

#include "filename.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QSet>
#include <QTemporaryDir>

#include <cerrno>
#include <cstdio>
#include <filesystem>
#include <system_error>
#include <utility>

#ifdef Q_OS_LINUX
#include <fcntl.h>
#include <linux/fs.h>
#include <unistd.h>
#endif

using namespace Qt::StringLiterals;

namespace wakaba {

namespace {

SaveProblem problemOf(const std::error_code &error)
{
    if (error == std::errc::no_space_on_device)
        return SaveProblem::DiskFull;
    if (error == std::errc::permission_denied || error == std::errc::operation_not_permitted
        || error == std::errc::read_only_file_system)
        return SaveProblem::NotAllowed;
    if (error == std::errc::no_such_file_or_directory || error == std::errc::not_a_directory)
        return SaveProblem::FolderGone;
    if (error == std::errc::filename_too_long)
        return SaveProblem::NameTooLong;
    return SaveProblem::Other;
}

QMutex namesMutex;
QSet<QString> proposedNames;

// No public placeholder: neither checking identity nor checking size can authorize a
// later destructive operation on a pathname that another program can replace.
std::error_code publishNew(const QString &working, const QString &path)
{
    const QByteArray from = QFile::encodeName(working);
    const QByteArray to = QFile::encodeName(path);
#ifdef Q_OS_LINUX
    if (::renameat2(AT_FDCWD, from.constData(), AT_FDCWD, to.constData(), RENAME_NOREPLACE) == 0)
        return {};
    if (errno != ENOSYS && errno != EINVAL && errno != EOPNOTSUPP)
        return {errno, std::generic_category()};
#endif
    // Hard-link creation is also atomic and never replaces an entry. If neither primitive
    // is supported, fail without touching the destination, rather than copy over it.
    std::error_code error;
    std::filesystem::create_hard_link(from.toStdString(), to.toStdString(), error);
    if (!error)
        QFile::remove(working);
    return error;
}

} // namespace

std::variant<SaveTarget, SaveProblem> SaveTarget::create(const QString &folder, const QString &name)
{
    SaveTarget target(folder, name);
    target.m_workingFolder = std::make_unique<QTemporaryDir>(
            QDir(folder).filePath(u".wakaba-XXXXXX"_s));
    if (!target.m_workingFolder->isValid())
        return problemOf({errno, std::generic_category()});
    if (const auto problem = target.takeName())
        return *problem;
    target.m_workingPath = target.m_workingFolder->filePath(u".download.part"_s);
    return target;
}

SaveTarget::SaveTarget(QString folder, QString name)
    : m_folder(std::move(folder)), m_name(std::move(name))
{
}

SaveTarget::SaveTarget(SaveTarget &&other) noexcept
    : m_folder(std::move(other.m_folder)),
      m_name(std::move(other.m_name)),
      m_path(std::move(other.m_path)),
      m_nameTaken(std::exchange(other.m_nameTaken, false)),
      m_workingPath(std::exchange(other.m_workingPath, {})),
      m_workingFolder(std::move(other.m_workingFolder))
{
}

SaveTarget &SaveTarget::operator=(SaveTarget &&other) noexcept
{
    if (this != &other) {
        discard();
        m_folder = std::move(other.m_folder);
        m_name = std::move(other.m_name);
        m_path = std::move(other.m_path);
        m_nameTaken = std::exchange(other.m_nameTaken, false);
        m_workingPath = std::exchange(other.m_workingPath, {});
        m_workingFolder = std::move(other.m_workingFolder);
    }
    return *this;
}

SaveTarget::~SaveTarget()
{
    discard();
}

std::optional<SaveProblem> SaveTarget::takeName()
{
    const QMutexLocker lock(&namesMutex);
    if (m_nameTaken)
        proposedNames.remove(m_path);
    m_nameTaken = false;
    for (int number = 0;; ++number) {
        const QString path = QDir(m_folder).filePath(numberedFileName(m_name, number));
        std::error_code error;
        const auto status = std::filesystem::symlink_status(
                QFile::encodeName(path).toStdString(), error);
        if (error && error != std::errc::no_such_file_or_directory)
            return problemOf(error);
        if (status.type() == std::filesystem::file_type::not_found
            && !proposedNames.contains(path)) {
            m_path = path;
            proposedNames.insert(path);
            m_nameTaken = true;
            return {};
        }
    }
}

std::optional<SaveProblem> SaveTarget::finish()
{
    for (;;) {
        const auto error = publishNew(m_workingPath, m_path);
        if (!error)
            break;
        if (error != std::errc::file_exists)
            return problemOf(error);
        if (const auto problem = takeName())
            return problem;
    }
    const QMutexLocker lock(&namesMutex);
    proposedNames.remove(m_path);
    m_nameTaken = false;
    m_workingPath.clear();
    m_workingFolder.reset();
    return {};
}

void SaveTarget::discard()
{
    if (m_workingFolder) {
        // The native download also removes its file on cancellation. Unlike
        // QDir::removeRecursively in older Qt, remove_all treats a child already
        // unlinked after enumeration as success and still removes the directory.
        std::error_code error;
        std::filesystem::remove_all(QFile::encodeName(m_workingFolder->path()).toStdString(),
                                    error);
        if (!error)
            m_workingFolder->setAutoRemove(false);
        // On another error QTemporaryDir retains its cleanup/reporting behavior.
    }
    m_workingFolder.reset();
    const QMutexLocker lock(&namesMutex);
    if (m_nameTaken)
        proposedNames.remove(m_path);
    m_workingPath.clear();
    m_nameTaken = false;
}

} // namespace wakaba
