// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "savetarget.h"

#include "filename.h"
#include "privatedirectory.h"
#include "privatefolder.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUuid>

#include <cerrno>
#include <cstdio>
#include <filesystem>
#include <system_error>
#include <utility>

#ifdef Q_OS_LINUX
#  include <fcntl.h>
#  include <linux/fs.h>
#  include <sys/stat.h>
#  include <unistd.h>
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
    if (error == std::errc::file_too_large)
        return SaveProblem::FileTooLarge;
    return SaveProblem::Other;
}

QMutex namesMutex;
QSet<QString> proposedNames;

std::error_code lastError()
{
    return {errno ? errno : EIO, std::generic_category()};
}

class Descriptor
{
public:
    explicit Descriptor(int value) : value(value) { }
    ~Descriptor()
    {
        if (value >= 0)
            ::close(value);
    }
    Descriptor(const Descriptor &) = delete;
    Descriptor &operator=(const Descriptor &) = delete;
    int value;
};

bool stopped(const std::atomic_bool *cancelled)
{
    return cancelled && cancelled->load();
}

std::error_code publishNew(int fromDirectory, const QByteArray &from, int toDirectory,
                           const QByteArray &to)
{
    if (::renameat2(fromDirectory, from.constData(), toDirectory, to.constData(), RENAME_NOREPLACE)
        == 0)
        return {};
    if (errno == EEXIST)
        return lastError();
    if (::linkat(fromDirectory, from.constData(), toDirectory, to.constData(), 0) == 0) {
        ::unlinkat(fromDirectory, from.constData(), 0);
        return {};
    }
    return lastError();
}

// Only our exclusive file is touched, through its descriptor. In particular,
// failure must never reopen a possibly replaced name for truncation.
std::error_code copyFile(int input, int output, const std::atomic_bool *cancelled,
                         const SaveCopyStep &step)
{
    char buffer[64 * 1024];
    qint64 total = 0;
    for (;;) {
        if (stopped(cancelled))
            return std::make_error_code(std::errc::operation_canceled);
        const ssize_t count = ::read(input, buffer, sizeof(buffer));
        if (count < 0) {
            if (errno == EINTR)
                continue;
            return lastError();
        }
        if (!count)
            break;
        ssize_t written = 0;
        while (written < count) {
            if (stopped(cancelled))
                return std::make_error_code(std::errc::operation_canceled);
            const ssize_t part = ::write(output, buffer + written, size_t(count - written));
            if (part < 0 && errno == EINTR)
                continue;
            if (part <= 0)
                return lastError();
            written += part;
        }
        total += count;
        if (step)
            step(total);
    }
    if (stopped(cancelled))
        return std::make_error_code(std::errc::operation_canceled);
    // Whoever may read the original may read the copy. Not every filesystem knows this.
    struct stat info{};
    if (::fstat(input, &info) == 0)
        ::fchmod(output, info.st_mode & 0777);
    if (::fsync(output) != 0)
        return lastError();
    return {};
}

class CopyFolder
{
public:
    explicit CopyFolder(int parent) : parent(parent)
    {
        name = ".wakaba-copy-" + QUuid::createUuid().toString(QUuid::WithoutBraces).toLatin1();
        if (::mkdirat(parent, name.constData(), 0700) != 0)
            return;
        descriptor =
                ::openat(parent, name.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        struct stat info{};
        if (descriptor >= 0
            && (::fstat(descriptor, &info) != 0 || info.st_uid != ::geteuid()
                || (info.st_mode & 0077))) {
            ::close(descriptor);
            descriptor = -1;
        }
    }
    ~CopyFolder()
    {
        if (descriptor < 0)
            return;
        if (ownsCopy)
            ::unlinkat(descriptor, ".copy", 0);
        if (ownsProbe)
            ::unlinkat(descriptor, ".probe", 0);
        if (ownsProbed)
            ::unlinkat(descriptor, ".probed", 0);
        struct stat held{}, named{};
        if (::fstat(descriptor, &held) == 0
            && ::fstatat(parent, name.constData(), &named, AT_SYMLINK_NOFOLLOW) == 0
            && held.st_dev == named.st_dev && held.st_ino == named.st_ino)
            ::unlinkat(parent, name.constData(), AT_REMOVEDIR);
        ::close(descriptor);
    }
    std::error_code probePublication()
    {
        Descriptor probe(
                ::openat(descriptor, ".probe", O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0600));
        if (probe.value < 0)
            return lastError();
        ownsProbe = true;
        const auto error = publishNew(descriptor, ".probe", descriptor, ".probed");
        ownsProbed = !error;
        return error;
    }
    int descriptor = -1;
    bool ownsCopy = false;

private:
    int parent;
    QByteArray name;
    bool ownsProbe = false;
    bool ownsProbed = false;
};

bool openedEntry(int directory, const QByteArray &name, int descriptor)
{
    struct stat opened{}, named{};
    return ::fstat(descriptor, &opened) == 0
            && ::fstatat(directory, name.constData(), &named, AT_SYMLINK_NOFOLLOW) == 0
            && opened.st_ino == named.st_ino && opened.st_dev == named.st_dev;
}

std::error_code copyNew(const QString &working, const QString &path,
                        const std::atomic_bool *cancelled, const SaveCopyStep &step,
                        QString &incomplete)
{
    Descriptor input(::open(QFile::encodeName(working).constData(), O_RDONLY | O_CLOEXEC));
    Descriptor parent(::open(QFile::encodeName(QFileInfo(path).absolutePath()).constData(),
                             O_PATH | O_DIRECTORY | O_CLOEXEC));
    if (input.value < 0 || parent.value < 0)
        return lastError();
    CopyFolder folder(parent.value);
    if (folder.descriptor < 0)
        return lastError();
    const auto probe = folder.probePublication();
    const bool hidden = !probe;
    if (probe && probe != std::errc::operation_not_supported
        && probe != std::errc::operation_not_permitted && probe != std::errc::function_not_supported
        && probe != std::errc::invalid_argument)
        return probe;
    const QByteArray finalName = QFile::encodeName(QFileInfo(path).fileName());
    const int directory = hidden ? folder.descriptor : parent.value;
    const QByteArray name = hidden ? QByteArray(".copy") : finalName;
    Descriptor output(
            ::openat(directory, name.constData(), O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0600));
    if (output.value < 0)
        return lastError();
    folder.ownsCopy = hidden;
    auto error = copyFile(input.value, output.value, cancelled, step);
    if (!error && stopped(cancelled))
        error = std::make_error_code(std::errc::operation_canceled);
    if (!error && hidden)
        error = publishNew(directory, name, parent.value, finalName);
    if (!error && !hidden) {
        if (!openedEntry(parent.value, finalName, output.value))
            error = std::make_error_code(std::errc::file_exists);
    }
    if (error) {
        // Even when the pathname has been replaced, only our open file is emptied.
        const bool emptied = ::ftruncate(output.value, 0) == 0;
        if (!hidden && openedEntry(parent.value, finalName, output.value)) {
            incomplete = path;
            if (!emptied)
                error = lastError();
        }
    }
    return error;
}

QString cacheRoot()
{
    return privateDirectory(QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation))
                                    .filePath(u"downloads"_s));
}

} // namespace

std::variant<SaveTarget, SaveProblem> SaveTarget::create(const QString &folder, const QString &name)
{
    SaveTarget target(folder, name);
    const QFileInfo destination(folder);
    if (!destination.isDir())
        return SaveProblem::FolderGone;
    if (!destination.isWritable())
        return SaveProblem::NotAllowed;
    if (const auto problem = target.takeName())
        return *problem;
    if (isPrivateDirectory(folder)) {
        target.m_workingFolder =
                std::make_unique<QTemporaryDir>(QDir(folder).filePath(u".wakaba-XXXXXX"_s));
        if (!target.m_workingFolder->isValid())
            return problemOf(lastError());
        target.m_workingPath = target.m_workingFolder->filePath(u".download.part"_s);
    } else {
        const QString cache = cacheRoot();
        if (cache.isEmpty())
            return SaveProblem::NotAllowed;
        target.m_cacheFolder =
                std::make_unique<PrivateFolder>(cache, true, PrivateFolder::Cleanup::AtStartup);
        if (target.m_cacheFolder->path().isEmpty())
            return SaveProblem::NotAllowed;
        target.m_workingPath = QDir(target.m_cacheFolder->path()).filePath(u".download.part"_s);
    }
    return target;
}

void SaveTarget::cleanCache()
{
    const QString root = cacheRoot();
    if (!root.isEmpty())
        PrivateFolder::clean(root);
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
      m_workingFolder(std::move(other.m_workingFolder)),
      m_cacheFolder(std::move(other.m_cacheFolder)),
      m_completeKept(std::exchange(other.m_completeKept, false)),
      m_incompletePath(std::move(other.m_incompletePath))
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
        m_cacheFolder = std::move(other.m_cacheFolder);
        m_completeKept = std::exchange(other.m_completeKept, false);
        m_incompletePath = std::move(other.m_incompletePath);
    }
    return *this;
}

SaveTarget::~SaveTarget()
{
    discard();
}

std::optional<SaveProblem> SaveTarget::takeName()
{
    releaseName();
    for (int number = 0;; ++number) {
        const QString path = QDir(m_folder).filePath(numberedFileName(m_name, number));
        std::error_code error;
        const auto status =
                std::filesystem::symlink_status(QFile::encodeName(path).toStdString(), error);
        if (error && error != std::errc::no_such_file_or_directory)
            return problemOf(error);
        if (status.type() == std::filesystem::file_type::not_found) {
            // Never hold the process-wide reservation mutex over filesystem I/O.
            const QMutexLocker lock(&namesMutex);
            if (!proposedNames.contains(path)) {
                m_path = path;
                proposedNames.insert(path);
                m_nameTaken = true;
                return {};
            }
        }
    }
}

std::optional<SaveProblem> SaveTarget::finish(const std::atomic_bool *cancelled,
                                              const SaveCopyStep &step)
{
    // A folder that can be written to need not be open for reading.
    Descriptor source(::open(QFile::encodeName(QFileInfo(m_workingPath).absolutePath()).constData(),
                             O_PATH | O_DIRECTORY | O_CLOEXEC));
    Descriptor destination(
            ::open(QFile::encodeName(m_folder).constData(), O_PATH | O_DIRECTORY | O_CLOEXEC));
    for (;;) {
        if (stopped(cancelled))
            return {};
        auto error = source.value < 0 || destination.value < 0
                ? lastError()
                : publishNew(source.value, QFile::encodeName(QFileInfo(m_workingPath).fileName()),
                             destination.value, QFile::encodeName(QFileInfo(m_path).fileName()));
        if (error && error != std::errc::file_exists
            && (error == std::errc::cross_device_link || error == std::errc::operation_not_supported
                || error == std::errc::operation_not_permitted
                || error == std::errc::function_not_supported
                || error == std::errc::invalid_argument))
            error = copyNew(m_workingPath, m_path, cancelled, step, m_incompletePath);
        if (!error)
            break;
        // Nobody wants it any more, whatever else went wrong meanwhile.
        if (stopped(cancelled))
            return {};
        if (error != std::errc::file_exists) {
            if (!keepComplete())
                return SaveProblem::Other;
            return problemOf(error);
        }
        if (const auto problem = takeName()) {
            if (!keepComplete())
                return SaveProblem::Other;
            return problem;
        }
    }
    releaseName();
    m_workingPath.clear();
    m_completeKept = false;
    if (m_workingFolder)
        m_workingFolder->setAutoRemove(true);
    m_workingFolder.reset();
    m_cacheFolder.reset();
    return {};
}

bool SaveTarget::keepComplete()
{
    if (QFileInfo(m_workingPath).isFile()) {
        m_completeKept = true;
        if (m_workingFolder)
            m_workingFolder->setAutoRemove(false);
        if (m_cacheFolder)
            return m_cacheFolder->keep();
    }
    return true;
}

void SaveTarget::discard()
{
    if (m_workingFolder && !m_completeKept) {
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
    releaseName();
    m_workingPath.clear();
}

void SaveTarget::releaseName()
{
    if (!m_nameTaken)
        return;
    const QMutexLocker lock(&namesMutex);
    proposedNames.remove(m_path);
    m_nameTaken = false;
}

} // namespace wakaba
