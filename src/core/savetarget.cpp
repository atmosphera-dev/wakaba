// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "savetarget.h"

#include "filename.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QUuid>

#include <cerrno>
#include <cstdio>
#include <filesystem>
#include <system_error>
#include <utility>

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

// Only succeeds when nothing had this name, not even a link that leads nowhere. Checking
// and creating are one step, so nothing can come between them.
std::error_code createNew(const QString &path)
{
    std::FILE *file = std::fopen(QFile::encodeName(path).constData(), "wx");
    if (!file)
        return {errno, std::generic_category()};
    std::fclose(file);
    return {};
}

// Whether this is still the empty file that keeps the name.
bool isPlaceholder(const QString &path)
{
    const QFileInfo info(path);
    return !info.isSymLink() && info.isFile() && info.size() == 0;
}

} // namespace

std::variant<SaveTarget, SaveProblem> SaveTarget::create(const QString &folder, const QString &name)
{
    SaveTarget target(folder, name);
    if (const auto problem = target.takeName())
        return *problem;
    // Nobody can guess this name, so nothing can wait there for us.
    target.m_workingPath = QDir(folder).filePath(
            u".wakaba-%1.part"_s.arg(QUuid::createUuid().toString(QUuid::Id128)));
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
      m_workingPath(std::exchange(other.m_workingPath, {}))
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
    }
    return *this;
}

SaveTarget::~SaveTarget()
{
    discard();
}

std::optional<SaveProblem> SaveTarget::takeName()
{
    for (int number = 0;; ++number) {
        const QString path = QDir(m_folder).filePath(numberedFileName(m_name, number));
        const auto error = createNew(path);
        if (!error) {
            m_path = path;
            m_nameTaken = true;
            return {};
        }
        if (error != std::errc::file_exists)
            return problemOf(error);
    }
}

std::optional<SaveProblem> SaveTarget::finish()
{
    if (!isPlaceholder(m_path)) {
        m_nameTaken = false;
        if (const auto problem = takeName())
            return problem;
    }
    std::error_code error;
    std::filesystem::rename(QFile::encodeName(m_workingPath).toStdString(),
                            QFile::encodeName(m_path).toStdString(), error);
    if (error)
        return problemOf(error);
    m_nameTaken = false;
    m_workingPath.clear();
    return {};
}

void SaveTarget::discard()
{
    if (!m_workingPath.isEmpty())
        QFile::remove(m_workingPath);
    if (m_nameTaken && isPlaceholder(m_path))
        QFile::remove(m_path);
    m_workingPath.clear();
    m_nameTaken = false;
}

} // namespace wakaba
