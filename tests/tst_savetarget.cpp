// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "savetarget.h"
#include "testfiles.h"

#include <QDir>
#include <QScopeGuard>
#include <QSet>
#include <QTemporaryDir>
#include <QTest>
#include <QProcess>
#include <QStandardPaths>
#include <cstdio>

#include <memory>

#ifdef Q_OS_LINUX
#  include <atomic>
#  include <cerrno>
#  include <cstring>
#  include <fcntl.h>
#  include <sys/stat.h>
#  include <sys/syscall.h>
#  include <unistd.h>

namespace {

std::atomic<bool> removeByWriter = false;
std::atomic<int> writerRemovals = 0;
std::atomic<bool> noAtomicPublication = false;
std::atomic<bool> noRenamePublication = false;
std::atomic<std::atomic_bool *> cancelledByFullDisk = nullptr;
std::atomic<int> renameAttempts = 0;
std::atomic<int> linkAttempts = 0;

// Deterministically model the native writer unlinking an enumerated staging file
// immediately before the cleanup's unlink. Both libc entry points use the same control.
int unlinkStaging(int directory, const char *path, int flags)
{
    const char *name = std::strrchr(path, '/');
    name = name ? name + 1 : path;
    if (flags == 0 && std::strcmp(name, ".download.part") == 0 && removeByWriter.exchange(false)) {
        if (::syscall(SYS_unlinkat, directory, path, flags) == 0) {
            ++writerRemovals;
            errno = ENOENT;
            return -1;
        }
        return -1;
    }
    return int(::syscall(SYS_unlinkat, directory, path, flags));
}

} // namespace

extern "C" int unlink(const char *path) noexcept
{
    return unlinkStaging(AT_FDCWD, path, 0);
}

extern "C" int unlinkat(int directory, const char *path, int flags) noexcept
{
    return unlinkStaging(directory, path, flags);
}

extern "C" int renameat2(int fromDirectory, const char *from, int toDirectory, const char *to,
                         unsigned int flags) noexcept
{
    ++renameAttempts;
    if (auto *cancelled = cancelledByFullDisk.load()) {
        *cancelled = true;
        errno = ENOSPC;
        return -1;
    }
    if (noAtomicPublication || noRenamePublication) {
        errno = EOPNOTSUPP;
        return -1;
    }
    return int(::syscall(SYS_renameat2, fromDirectory, from, toDirectory, to, flags));
}

extern "C" int linkat(int fromDirectory, const char *from, int toDirectory, const char *to,
                      int flags) noexcept
{
    ++linkAttempts;
    if (cancelledByFullDisk) {
        errno = ENOSPC;
        return -1;
    }
    if (noAtomicPublication) {
        errno = EOPNOTSUPP;
        return -1;
    }
    return int(::syscall(SYS_linkat, fromDirectory, from, toDirectory, to, flags));
}
#endif

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestSaveTarget : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<QTemporaryDir> m_folder;
    std::unique_ptr<QTemporaryDir> m_cache;
    QByteArray m_previousCache;
    mutable QSet<QString> m_workingFolders;

    QString in(const QString &name) const { return m_folder->filePath(name); }

    QStringList files() const
    {
        return QDir(m_folder->path())
                .entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
                           QDir::Name);
    }

    std::variant<SaveTarget, SaveProblem> createAt(const QString &folder,
                                                   const QString &name = u"a.pdf"_s) const
    {
        auto result = SaveTarget::create(folder, name);
        if (const auto *target = std::get_if<SaveTarget>(&result))
            m_workingFolders.insert(QFileInfo(target->workingPath()).absolutePath());
        return result;
    }

    std::variant<SaveTarget, SaveProblem> create(const QString &name = u"a.pdf"_s) const
    {
        return createAt(m_folder->path(), name);
    }

private slots:
    void init()
    {
        m_folder = std::make_unique<QTemporaryDir>();
        QVERIFY(m_folder->isValid());
        m_cache = std::make_unique<QTemporaryDir>();
        QVERIFY(m_cache->isValid());
        m_previousCache = qgetenv("XDG_CACHE_HOME");
        qputenv("XDG_CACHE_HOME", QFile::encodeName(m_cache->path()));
        m_workingFolders.clear();
    }

    void cleanup()
    {
        const auto restore = qScopeGuard([this] {
            if (m_previousCache.isNull())
                qunsetenv("XDG_CACHE_HOME");
            else
                qputenv("XDG_CACHE_HOME", m_previousCache);
        });
        for (const QString &folder : std::as_const(m_workingFolders))
            QVERIFY2(!QFileInfo::exists(folder), qPrintable(folder));
    }

    void saving()
    {
        {
            auto result = create();
            auto &target = std::get<SaveTarget>(result);
            QCOMPARE(target.path(), in(u"a.pdf"_s));
            QCOMPARE(files().size(), 1);
            QVERIFY(writeFile(target.workingPath(), "lava"));
            QVERIFY(QFileInfo(target.workingPath()).isHidden());
            QCOMPARE(files().size(), 1);
            QVERIFY(target.workingPath().startsWith(m_folder->path() + u'/'));
            QVERIFY(!QFileInfo::exists(target.path()));
            const QFileInfo privateFolder(QFileInfo(target.workingPath()).absolutePath());
            QVERIFY(!(privateFolder.permissions()
                      & (QFile::ReadGroup | QFile::WriteGroup | QFile::ExeGroup | QFile::ReadOther
                         | QFile::WriteOther | QFile::ExeOther)));

            QCOMPARE(target.finish(), std::nullopt);
            QCOMPARE(target.path(), in(u"a.pdf"_s));
        }
        QCOMPARE(files(), {u"a.pdf"_s});
        QCOMPARE(readFile(in(u"a.pdf"_s)), QByteArray("lava"));
        QVERIFY(!QFileInfo(in(u"a.pdf"_s)).isExecutable());
    }

    void emptyFileStays()
    {
        {
            auto result = create();
            auto &target = std::get<SaveTarget>(result);
            QVERIFY(writeFile(target.workingPath(), ""));
            QCOMPARE(target.finish(), std::nullopt);
        }
        QCOMPARE(files(), {u"a.pdf"_s});
    }

    void unfinishedLeavesNothing()
    {
        {
            auto result = create();
            QVERIFY(writeFile(std::get<SaveTarget>(result).workingPath(), "la"));
        }
        QCOMPARE(files(), {});
        QVERIFY(QDir(m_folder->path())
                        .entryList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot)
                        .isEmpty());
    }

    void nativeWriterCanRemoveAnEnumeratedFile()
    {
#ifdef Q_OS_LINUX
        auto target = std::make_unique<SaveTarget>(std::get<SaveTarget>(create()));
        QVERIFY(writeFile(target->workingPath(), "la"));
        writerRemovals = 0;
        removeByWriter = true;
        const auto restore = qScopeGuard([] { removeByWriter = false; });
        target.reset();
        QCOMPARE(writerRemovals.load(), 1);
        QVERIFY(QDir(m_folder->path())
                        .entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot)
                        .isEmpty());
#else
        QSKIP("The deterministic native unlink control uses Linux syscalls");
#endif
    }

    void assigningEndsTheFirst()
    {
        auto first = std::get<SaveTarget>(create());
        QVERIFY(writeFile(first.workingPath(), "la"));
        first = std::get<SaveTarget>(create(u"b.pdf"_s));
        QCOMPARE(files().size(), 1); // Only the second target's live private folder.
        QCOMPARE(first.path(), in(u"b.pdf"_s));
    }

    void existingFilesAreLeftAlone()
    {
        QVERIFY(writeFile(in(u"a.pdf"_s), "mine"));
        QVERIFY(writeFile(in(u"a (1).pdf"_s), ""));
        QVERIFY(QDir(m_folder->path()).mkdir(u"a (2).pdf"_s));
        {
            auto result = create();
            auto &target = std::get<SaveTarget>(result);
            QCOMPARE(target.path(), in(u"a (3).pdf"_s));
            QVERIFY(writeFile(target.workingPath(), "lava"));
            QCOMPARE(target.finish(), std::nullopt);
        }
        QCOMPARE(files(),
                 QStringList({u"a (1).pdf"_s, u"a (2).pdf"_s, u"a (3).pdf"_s, u"a.pdf"_s}));
        QCOMPARE(readFile(in(u"a.pdf"_s)), QByteArray("mine"));
        QCOMPARE(readFile(in(u"a (1).pdf"_s)), QByteArray());
        QCOMPARE(readFile(in(u"a (3).pdf"_s)), QByteArray("lava"));
    }

    // Someone could leave a link to make us write somewhere else.
    void linksAreNotFollowed()
    {
        const QTemporaryDir elsewhere;
        const QString victim = elsewhere.filePath(u"victim"_s);
        QVERIFY(QFile::link(victim, in(u"a.pdf"_s)));
        auto result = create();
        auto &target = std::get<SaveTarget>(result);
        QCOMPARE(target.path(), in(u"a (1).pdf"_s));
        QVERIFY(!QFile::exists(victim));

        // Now the name we have is replaced by a link.
        QVERIFY(QFile::link(victim, target.path()));
        QVERIFY(writeFile(target.workingPath(), "lava"));
        QCOMPARE(target.finish(), std::nullopt);
        QCOMPARE(target.path(), in(u"a (2).pdf"_s));
        QVERIFY(!QFile::exists(victim));
        QVERIFY(QFileInfo(in(u"a (1).pdf"_s)).isSymLink());
        QCOMPARE(readFile(target.path()), QByteArray("lava"));
    }

    void nameTakenByOthersMeanwhile()
    {
        auto result = create();
        auto &target = std::get<SaveTarget>(result);
        QVERIFY(writeFile(target.path(), "theirs"));
        QVERIFY(writeFile(target.workingPath(), "lava"));
        QCOMPARE(target.finish(), std::nullopt);
        QCOMPARE(target.path(), in(u"a (1).pdf"_s));
        QCOMPARE(readFile(in(u"a.pdf"_s)), QByteArray("theirs"));
        QCOMPARE(readFile(target.path()), QByteArray("lava"));
    }

    void nameTakenByOthersStaysWhenUnfinished()
    {
        {
            auto result = create();
            QVERIFY(writeFile(std::get<SaveTarget>(result).path(), "theirs"));
        }
        QCOMPARE(files(), {u"a.pdf"_s});
        QCOMPARE(readFile(in(u"a.pdf"_s)), QByteArray("theirs"));
    }

    void destinationRemainsUnusedUntilCompletion()
    {
        auto result = create();
        auto &target = std::get<SaveTarget>(result);
        QVERIFY(!QFileInfo::exists(target.path()));
        QVERIFY(writeFile(target.workingPath(), "lava"));
        QCOMPARE(target.finish(), std::nullopt);
        QCOMPARE(target.path(), in(u"a.pdf"_s));
        QCOMPARE(readFile(target.path()), QByteArray("lava"));
    }

    void emptyForeignFileIsPreserved_data()
    {
        QTest::addColumn<bool>("finish");
        QTest::newRow("finish") << true;
        QTest::newRow("cancel") << false;
    }

    void emptyForeignFileIsPreserved()
    {
        QFETCH(bool, finish);
        {
            auto target = std::get<SaveTarget>(create());
            QVERIFY(writeFile(target.path(), ""));
            QVERIFY(writeFile(target.workingPath(), "lava"));
            if (finish) {
                QCOMPARE(target.finish(), std::nullopt);
                QCOMPARE(target.path(), in(u"a (1).pdf"_s));
                QCOMPARE(readFile(target.path()), QByteArray("lava"));
            }
        }
        QVERIFY(QFileInfo::exists(in(u"a.pdf"_s)));
        QCOMPARE(readFile(in(u"a.pdf"_s)), QByteArray());
    }

    void sameNameTwice()
    {
        const auto first = create();
        const auto second = create();
        QCOMPARE(std::get<SaveTarget>(first).path(), in(u"a.pdf"_s));
        QCOMPARE(std::get<SaveTarget>(second).path(), in(u"a (1).pdf"_s));
    }

    void exclusiveCopyPreservesCollisions()
    {
#ifdef Q_OS_LINUX
        noAtomicPublication = true;
        const auto restore = qScopeGuard([] { noAtomicPublication = false; });
        renameAttempts = 0;
        linkAttempts = 0;
        {
            auto target = std::get<SaveTarget>(create());
            QVERIFY(writeFile(target.path(), "mine"));
            const QByteArray complete(200000, 'x');
            QVERIFY(writeFile(target.workingPath(), complete));
            QVERIFY(QFile::setPermissions(target.workingPath(),
                                          QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup
                                                  | QFile::ReadOther));
            const auto permissions = QFile::permissions(target.workingPath());
            QCOMPARE(target.finish(), std::nullopt);
            QCOMPARE(target.path(), in(u"a (1).pdf"_s));
            QCOMPARE(readFile(target.path()), complete);
            QCOMPARE(QFile::permissions(target.path()), permissions);
            QCOMPARE(readFile(in(u"a.pdf"_s)), QByteArray("mine"));
            QVERIFY(target.retainedPath().isEmpty());
        }
        QVERIFY(renameAttempts >= 2);
        QVERIFY(linkAttempts >= 2);
        QCOMPARE(files(), QStringList({u"a (1).pdf"_s, u"a.pdf"_s}));
#else
        QSKIP("The publication fault control uses Linux syscalls");
#endif
    }

    void hardLinkFallbackDoesNotCopy()
    {
        noRenamePublication = true;
        const auto reset = qScopeGuard([] { noRenamePublication = false; });
        auto target = std::get<SaveTarget>(create());
        QVERIFY(writeFile(target.workingPath(), "complete"));
        bool copied = false;
        QCOMPARE(target.finish(nullptr, [&](qint64) { copied = true; }), std::nullopt);
        QVERIFY(!copied);
        QCOMPARE(readFile(target.path()), QByteArray("complete"));
    }

    void normalDestinationDoesNotDependOnHomeCache()
    {
        const QString blocked = in(u"not-a-cache-directory"_s);
        QVERIFY(writeFile(blocked, "unchanged"));
        qputenv("XDG_CACHE_HOME", QFile::encodeName(blocked));
        auto result = create();
        QVERIFY(std::holds_alternative<SaveTarget>(result));
        auto &target = std::get<SaveTarget>(result);
        QVERIFY(target.workingPath().startsWith(m_folder->path() + u'/'));
        QVERIFY(writeFile(target.workingPath(), "complete"));
        bool copied = false;
        QCOMPARE(target.finish(nullptr, [&](qint64) { copied = true; }), std::nullopt);
        QVERIFY(!copied);
        QCOMPARE(readFile(target.path()), QByteArray("complete"));
        QCOMPARE(readFile(blocked), QByteArray("unchanged"));
    }

    void completeFileSurvivesPublicationFailure()
    {
        const QString shared = qEnvironmentVariable("WAKABA_SHARED_TEST_FOLDER");
        if (shared.isEmpty())
            QSKIP("Needs the owned shared-destination fixture");
        QTemporaryDir choice(QDir(shared).filePath(u"choice-XXXXXX"_s));
        QVERIFY(choice.isValid());
        const QString destination = choice.path();
        QString kept;
        {
            auto target = std::get<SaveTarget>(createAt(destination));
            QVERIFY(writeFile(target.workingPath(), "complete"));
            // Staging must not disappear with a removed destination.
            QVERIFY(!target.workingPath().startsWith(destination + u'/'));
            QVERIFY(QDir(destination).removeRecursively());
            QCOMPARE(target.finish(), SaveProblem::FolderGone);
            kept = target.retainedPath();
            QVERIFY(!kept.isEmpty());
            SaveTarget moved(std::move(target));
            QCOMPARE(moved.retainedPath(), kept);
            QVERIFY(target.retainedPath().isEmpty());
        }
        QCOMPARE(readFile(kept), QByteArray("complete"));
        QVERIFY(QDir(QFileInfo(kept).absolutePath()).removeRecursively());
        QCOMPARE(files(), QStringList());
    }

    void exclusiveCopyFailureKeepsTheCompleteFile()
    {
#ifdef Q_OS_LINUX
        noAtomicPublication = true;
        const auto restoreAtomic = qScopeGuard([] { noAtomicPublication = false; });
        QString kept;
        {
            auto target = std::get<SaveTarget>(create());
            QVERIFY(writeFile(target.workingPath(), "complete"));
            QVERIFY(QFile::setPermissions(m_folder->path(), QFile::ReadOwner | QFile::ExeOwner));
            const auto restorePermissions = qScopeGuard([this] {
                QFile::setPermissions(m_folder->path(),
                                      QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            });
            QCOMPARE(target.finish(), SaveProblem::NotAllowed);
            kept = target.retainedPath();
        }
        QCOMPARE(readFile(kept), QByteArray("complete"));
        QVERIFY(QDir(QFileInfo(kept).absolutePath()).removeRecursively());
        QCOMPARE(files(), QStringList());
#else
        QSKIP("The publication fault control uses Linux syscalls");
#endif
    }

    void savesToFat()
    {
        const QString mount = qEnvironmentVariable("WAKABA_TEST_FAT_FOLDER");
        if (mount.isEmpty())
            QSKIP("Needs the owned FAT filesystem fixture");
        QTemporaryDir destination(QDir(mount).filePath(u"wakaba-XXXXXX"_s));
        QVERIFY(destination.isValid());
        auto target = std::get<SaveTarget>(createAt(destination.path()));
        QVERIFY(target.workingPath().startsWith(destination.path() + u'/'));
        const QByteArray complete(200000, 'f');
        QVERIFY(writeFile(target.workingPath(), complete));
        QVERIFY(writeFile(target.path(), "mine"));
        QCOMPARE(target.finish(), std::nullopt);
        QCOMPARE(readFile(QDir(destination.path()).filePath(u"a.pdf"_s)), QByteArray("mine"));
        QCOMPARE(readFile(target.path()), complete);
        QVERIFY(target.retainedPath().isEmpty());
        QVERIFY(target.workingPath().isEmpty());
    }

    void cacheCrashCleanup_data()
    {
        QTest::addColumn<bool>("keep");
        QTest::addColumn<bool>("markerFailure");
        QTest::newRow("abandoned") << false << false;
        QTest::newRow("intentionally kept") << true << false;
        QTest::newRow("retained without directory write permission") << true << true;
    }

    void directCancellationEmptiesOnlyOurOpenedFile()
    {
        noAtomicPublication = true;
        const auto reset = qScopeGuard([] { noAtomicPublication = false; });
        auto target = std::get<SaveTarget>(create());
        QVERIFY(writeFile(target.workingPath(), QByteArray(4 * 1024 * 1024, 'x')));
        std::atomic_bool cancelled = false;
        QCOMPARE(target.finish(&cancelled, [&](qint64) { cancelled = true; }), std::nullopt);
        QCOMPARE(QFileInfo(target.path()).size(), 0);
        QCOMPARE(target.incompletePath(), target.path());
        QVERIFY(target.retainedPath().isEmpty());
    }

    void folderThatCannotBeRead_data()
    {
        QTest::addColumn<bool>("copied");
        QTest::newRow("moved there") << false;
        QTest::newRow("copied there") << true;
    }
    void folderThatCannotBeRead()
    {
        QFETCH(bool, copied);
        noAtomicPublication = copied;
        const auto reset = qScopeGuard([] { noAtomicPublication = false; });
        const QString folder = in(u"closed"_s);
        QVERIFY(QDir().mkpath(folder));
        const auto all = QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner;
        QVERIFY(QFile::setPermissions(folder, QFile::WriteOwner | QFile::ExeOwner));
        const auto restore = qScopeGuard([&] { QFile::setPermissions(folder, all); });
        {
            auto result = createAt(folder);
            QVERIFY(std::holds_alternative<SaveTarget>(result));
            auto &target = std::get<SaveTarget>(result);
            QVERIFY(writeFile(target.workingPath(), "lava"));
            QCOMPARE(target.finish(), std::nullopt);
            QCOMPARE(target.path(), folder + u"/a.pdf"_s);
        }
        QCOMPARE(readFile(folder + u"/a.pdf"_s), QByteArray("lava"));
        QVERIFY(QFile::setPermissions(folder, all));
        QCOMPARE(QDir(folder).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot),
                 QStringList{u"a.pdf"_s});
    }

    void nothingIsKeptOfACancelledFile()
    {
        {
            auto target = std::get<SaveTarget>(create());
            QVERIFY(writeFile(target.workingPath(), "complete"));
            std::atomic_bool cancelled = false;
            cancelledByFullDisk = &cancelled;
            const auto reset = qScopeGuard([] { cancelledByFullDisk = nullptr; });
            QCOMPARE(target.finish(&cancelled), std::nullopt);
            QVERIFY(cancelled);
            QCOMPARE(target.retainedPath(), QString());
            QVERIFY(!target.workingPath().isEmpty());
        }
        QCOMPARE(files(), QStringList());
    }

    void directCancellationNeverTruncatesAReplacementPath()
    {
        noAtomicPublication = true;
        const auto reset = qScopeGuard([] { noAtomicPublication = false; });
        auto target = std::get<SaveTarget>(create());
        QVERIFY(writeFile(target.workingPath(), QByteArray(4 * 1024 * 1024, 'x')));
        std::atomic_bool cancelled = false;
        const QString detached = in(u"detached"_s);
        bool replaced = false;
        QCOMPARE(target.finish(
                         &cancelled,
                         [&](qint64) {
                             struct stat before{}, after{};
                             const QByteArray original = QFile::encodeName(target.path());
                             const QByteArray moved = QFile::encodeName(detached);
                             // QFile::rename can copy-and-unlink when this test disables its
                             // no-replace primitives. Move the open inode, not a copy of its bytes.
                             replaced = ::stat(original.constData(), &before) == 0
                                     && ::rename(original.constData(), moved.constData()) == 0
                                     && ::stat(moved.constData(), &after) == 0
                                     && before.st_dev == after.st_dev
                                     && before.st_ino == after.st_ino
                                     && writeFile(target.path(), "mine");
                             cancelled = true;
                         }),
                 std::nullopt);
        QVERIFY(replaced);
        QCOMPARE(readFile(target.path()), QByteArray("mine"));
        QCOMPARE(QFileInfo(detached).size(), 0);
        QVERIFY(target.incompletePath().isEmpty());
    }

    void fullDestinationDuringCopy_data()
    {
        QTest::addColumn<bool>("direct");
        QTest::newRow("hidden publication") << false;
        QTest::newRow("direct-only filesystem") << true;
    }

    void fullDestinationDuringCopy()
    {
        QFETCH(bool, direct);
        const QString disk = qEnvironmentVariable("WAKABA_COPY_SMALL_DISK");
        if (disk.isEmpty())
            QSKIP("Needs the owned small shared filesystem fixture");
        noAtomicPublication = direct;
        const auto reset = qScopeGuard([] { noAtomicPublication = false; });
        const QByteArray content(4'000'000, 'x');
        QString kept, final;
        {
            auto target = std::get<SaveTarget>(createAt(disk, u"large.bin"_s));
            final = target.path();
            QVERIFY(!target.workingPath().startsWith(disk + u'/'));
            QVERIFY(writeFile(target.workingPath(), content));
            qint64 copied = 0;
            QCOMPARE(target.finish(nullptr, [&](qint64 count) { copied = count; }),
                     SaveProblem::DiskFull);
            QVERIFY(copied > 0);
            kept = target.retainedPath();
            QVERIFY(!kept.isEmpty());
            QCOMPARE(target.incompletePath().isEmpty(), !direct);
        }
        QCOMPARE(readFile(kept), content);
        if (direct) {
            QVERIFY(QFileInfo::exists(final));
            QCOMPARE(QFileInfo(final).size(), 0);
            QVERIFY(QFile::remove(final));
        } else {
            QVERIFY(!QFileInfo::exists(final));
        }
        QVERIFY(QDir(QFileInfo(kept).absolutePath()).removeRecursively());
    }

    void cacheCrashCleanup()
    {
        QFETCH(bool, keep);
        QFETCH(bool, markerFailure);
        const QString shared = qEnvironmentVariable("WAKABA_SHARED_TEST_FOLDER");
        if (shared.isEmpty())
            QSKIP("Needs the owned shared-destination fixture");
        QProcess child;
        child.start(QCoreApplication::applicationFilePath(),
                    {u"--cache-child"_s, shared, keep ? u"keep"_s : u"partial"_s,
                     markerFailure ? u"no-marker"_s : u"marker"_s});
        QVERIFY(child.waitForReadyRead());
        const QString file = QString::fromUtf8(child.readAllStandardOutput()).trimmed();
        QVERIFY2(QFileInfo::exists(file), qPrintable(file));
        child.kill();
        QVERIFY(child.waitForFinished());
        SaveTarget::cleanCache();
        QCOMPARE(QFileInfo::exists(file), keep);
        if (keep)
            QCOMPARE(readFile(file), QByteArray("complete"));
    }

    void folderIsGone()
    {
        const auto missing = SaveTarget::create(in(u"no/folder"_s), u"a.pdf"_s);
        QCOMPARE(std::get<SaveProblem>(missing), SaveProblem::FolderGone);
        QVERIFY(writeFile(in(u"file"_s), ""));
        const auto file = SaveTarget::create(in(u"file"_s), u"a.pdf"_s);
        QCOMPARE(std::get<SaveProblem>(file), SaveProblem::FolderGone);

        QVERIFY(QDir(m_folder->path()).mkdir(u"soon gone"_s));
        auto result = createAt(in(u"soon gone"_s));
        QVERIFY(QDir(in(u"soon gone"_s)).removeRecursively());
        QCOMPARE(std::get<SaveTarget>(result).finish(), SaveProblem::FolderGone);
    }

    void workingFileIsGone()
    {
        auto result = create();
        QVERIFY(std::get<SaveTarget>(result).finish().has_value());
        result = SaveProblem::Other;
        QCOMPARE(files(), {});
    }

    void folderCannotBeWritten()
    {
        QVERIFY(QFile::setPermissions(m_folder->path(), QFile::ReadOwner | QFile::ExeOwner));
        const auto result = create();
        QVERIFY(QFile::setPermissions(m_folder->path(),
                                      QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        if (std::holds_alternative<SaveTarget>(result))
            QSKIP("this user can write everywhere");
        QCOMPARE(std::get<SaveProblem>(result), SaveProblem::NotAllowed);
        QCOMPARE(files(), {});
    }

    void nameTooLong()
    {
        const auto result = create(QString(300, u'a'));
        QCOMPARE(std::get<SaveProblem>(result), SaveProblem::NameTooLong);
        QCOMPARE(files(), {});
    }
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc == 5 && qstrcmp(argv[1], "--cache-child") == 0) {
        QTemporaryDir destination(
                QDir(QString::fromLocal8Bit(argv[2])).filePath(u"child-XXXXXX"_s));
        auto target = std::get<SaveTarget>(SaveTarget::create(destination.path(), u"file.bin"_s));
        if (!writeFile(target.workingPath(), "complete"))
            return 2;
        if (qstrcmp(argv[3], "keep") == 0) {
            QDir(destination.path()).removeRecursively();
            if (qstrcmp(argv[4], "no-marker") == 0)
                QFile::setPermissions(QFileInfo(target.workingPath()).absolutePath(),
                                      QFile::ReadOwner | QFile::ExeOwner);
            if (!target.finish() || target.retainedPath().isEmpty())
                return 3;
        }
        std::printf("%s\n", qPrintable(target.workingPath()));
        std::fflush(stdout);
        return app.exec();
    }
    TestSaveTarget test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_savetarget.moc"
