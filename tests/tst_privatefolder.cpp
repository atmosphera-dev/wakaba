// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "privatefolder.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>

#include <cstdio>
#include <memory>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestPrivateFolder : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<QTemporaryDir> m_parent;

    QString in(const QString &name) const { return m_parent->filePath(name); }
    QStringList entries() const
    {
        return QDir(m_parent->path())
                .entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
    }
    static bool write(const QString &path, const QByteArray &content = "x")
    {
        QFile file(path);
        return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
    }
    // A folder like one that a program left behind when it crashed.
    QString leaveBehind(const QString &name) const
    {
        const QString path = in(name);
        QDir().mkpath(path + u"/inside"_s);
        write(path + u"/inside/half a file"_s);
        // The number of a process that can't be there.
        write(path + u"/lock"_s, "4194304\nwakaba\n\n\n\n");
        return path;
    }

private slots:
    void init()
    {
        m_parent = std::make_unique<QTemporaryDir>();
        QVERIFY(m_parent->isValid());
    }

    void onlyForThisUserAndOnlyForThisRun()
    {
        {
            const PrivateFolder folder(m_parent->path());
            QCOMPARE(QFileInfo(folder.path()).absolutePath(), m_parent->path());
            QCOMPARE(QFile::permissions(folder.path())
                             & ~(QFile::ReadUser | QFile::WriteUser | QFile::ExeUser),
                     QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            QVERIFY(write(folder.path() + u"/something"_s));
        }
        QCOMPARE(entries(), QStringList());
    }

    void leftoversAreRemoved()
    {
        leaveBehind(u"wakaba-abc123"_s);
        const PrivateFolder folder(m_parent->path());
        QCOMPARE(entries(), QStringList{QFileInfo(folder.path()).fileName()});
    }

    void cacheCreationDefersSweepingUntilStartup()
    {
        const QString leftover = leaveBehind(u"wakaba-abc123"_s);
        const PrivateFolder active(m_parent->path(), true, PrivateFolder::Cleanup::AtStartup);
        QVERIFY(!active.path().isEmpty());
        QVERIFY(QFileInfo::exists(leftover));
        PrivateFolder::clean(m_parent->path());
        QVERIFY(!QFileInfo::exists(leftover));
        QVERIFY(QFileInfo::exists(active.path()));
    }

    void contentionSkipsCleanupWithoutPreventingStartup()
    {
        const QString leftover = leaveBehind(u"wakaba-abc123"_s);
        QLockFile lifecycle(privateFolderLockPath(m_parent->path()));
        lifecycle.setStaleLockTime(0);
        QVERIFY(lifecycle.tryLock());
        {
            const PrivateFolder accepted(m_parent->path());
            QVERIFY(!accepted.path().isEmpty());
            QVERIFY(QFileInfo(accepted.path()).isDir());
            QVERIFY(QFileInfo(leftover).isDir());
            QVERIFY(write(accepted.path() + u"/something"_s));
        }
        // Its own folder never stays for later.
        QCOMPARE(entries(), QStringList{QFileInfo(leftover).fileName()});
        lifecycle.unlock();
        const PrivateFolder accepted(m_parent->path());
        QVERIFY(!accepted.path().isEmpty());
        QVERIFY(QFileInfo(accepted.path()).isDir());
        QVERIFY(!QFileInfo::exists(leftover));
    }

    void lockUsesRuntimeOrCacheNotTemporaryParent()
    {
        QTemporaryDir runtime;
        const QByteArray previous = qgetenv("XDG_RUNTIME_DIR");
        const auto restore = qScopeGuard([&] {
            if (previous.isNull())
                qunsetenv("XDG_RUNTIME_DIR");
            else
                qputenv("XDG_RUNTIME_DIR", previous);
        });
        qputenv("XDG_RUNTIME_DIR", QFile::encodeName(runtime.path()));
        const QString lock = privateFolderLockPath(m_parent->path());
        QVERIFY(lock.startsWith(runtime.path() + u'/'));
        QVERIFY(!lock.startsWith(m_parent->path() + u'/'));
        QVERIFY(privateFolderLockPath(in(u"other"_s)) != lock);
        qunsetenv("XDG_RUNTIME_DIR");
        const QString cached = privateFolderLockPath(m_parent->path());
        QVERIFY(!cached.isEmpty());
        QVERIFY(!cached.startsWith(m_parent->path() + u'/'));
        QVERIFY(cached != lock);
        const QString unavailable = runtime.filePath(u"not-a-directory"_s);
        QVERIFY(write(unavailable));
        qputenv("XDG_RUNTIME_DIR", QFile::encodeName(unavailable));
        QCOMPARE(privateFolderLockPath(m_parent->path()), cached);
    }

    void sharedTemporaryRootNoLongerOwnsTheLifecycleLock()
    {
        const auto owner = QFileInfo(QDir::homePath()).ownerId();
        const QString obsolete = in(u".wakaba-folders-%1.lock"_s.arg(owner));
        QVERIFY(write(obsolete, "not a lock"));
        {
            const PrivateFolder folder(m_parent->path());
            QVERIFY(!folder.path().isEmpty());
        }
        QCOMPARE(entries(), QStringList{QFileInfo(obsolete).fileName()});
    }

    void programThatIsKilled()
    {
        QProcess program;
        program.start(QCoreApplication::applicationFilePath(), {u"--hold"_s, m_parent->path()});
        QVERIFY(program.waitForReadyRead());
        const QString left = QString::fromUtf8(program.readAllStandardOutput());
        QVERIFY(QFileInfo(left).isDir());
        // While it runs, it keeps its folder.
        {
            const PrivateFolder folder(m_parent->path());
        }
        QVERIFY(QFileInfo(left).isDir());
        program.kill();
        QVERIFY(program.waitForFinished());
        {
            const PrivateFolder folder(m_parent->path());
        }
        QCOMPARE(entries(), QStringList());
    }

    void othersThatRunAreLeftAlone()
    {
        const PrivateFolder first(m_parent->path());
        QVERIFY(write(first.path() + u"/arriving"_s));
        {
            const PrivateFolder second(m_parent->path());
            QVERIFY(second.path() != first.path());
            QCOMPARE(entries().size(), 2);
        }
        QVERIFY(QFileInfo::exists(first.path() + u"/arriving"_s));
    }

    // It has no lock for a moment.
    void oneThatIsJustBeingMade()
    {
        QVERIFY(QDir().mkpath(in(u"wakaba-abc123"_s)));
        const PrivateFolder folder(m_parent->path());
        QCOMPARE(entries().size(), 2);
    }

    void whatIsNotOurs()
    {
        const QString target = in(u"documents"_s);
        QVERIFY(QDir().mkpath(target));
        QVERIFY(write(target + u"/letter"_s));
        QVERIFY(QFile::link(target, in(u"wakaba-linked"_s)));
        QVERIFY(QDir().mkpath(in(u"wakaba-notes-of-mine"_s)));
        const QString leftover = leaveBehind(u"wakaba-abc123"_s);
        QVERIFY(QFile::link(target, leftover + u"/link"_s));
        const PrivateFolder folder(m_parent->path());
        QVERIFY(!QFileInfo::exists(leftover));
        QVERIFY(QFileInfo::exists(target + u"/letter"_s));
        QVERIFY(QFileInfo(in(u"wakaba-linked"_s)).isSymLink());
        QVERIFY(QFileInfo::exists(in(u"wakaba-notes-of-mine"_s)));
    }

    void noPlaceForIt()
    {
        const PrivateFolder folder(in(u"nowhere"_s));
        QCOMPARE(folder.path(), QString());
        QCOMPARE(entries(), QStringList());
    }
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc == 3 && qstrcmp(argv[1], "--hold") == 0) {
        const PrivateFolder folder(QString::fromLocal8Bit(argv[2]));
        std::fputs(qPrintable(folder.path()), stdout);
        std::fflush(stdout);
        return QCoreApplication::exec();
    }
    TestPrivateFolder test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_privatefolder.moc"
