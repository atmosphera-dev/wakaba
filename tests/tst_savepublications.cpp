// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later
#include "downloadlist.h"
#include "savefolders.h"
#include "savetarget.h"
#include "publicationfortests.h"
#include "testfiles.h"
#include <QSemaphore>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QThreadPool>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestSavePublications : public QObject
{
    Q_OBJECT
private slots:
    // Cancelled when the worker has already failed and kept the file.
    void cancellingAfterAFailureNamesTheKeptFile()
    {
        const QString shared = qEnvironmentVariable("WAKABA_SHARED_TEST_FOLDER");
        if (shared.isEmpty())
            QSKIP("Needs the owned shared-destination fixture");
        QTemporaryDir directory(QDir(shared).filePath(u"cancel-XXXXXX"_s));
        QVERIFY(directory.isValid());
        DownloadList list(QStringList{directory.path()});
        auto target = std::get<SaveTarget>(SaveTarget::create(directory.path(), u"file.bin"_s));
        const QString working = target.workingPath();
        const QString final = target.path();
        QVERIFY(writeFile(working, "complete"));
        const auto id = list.add({.fileName = u"file.bin"_s,
                                  .save = [final](const QString &, const QString &)
                                          -> std::variant<QString, SaveProblem> { return final; },
                                  .cancel = [] {}});
        list.save(id, u"file.bin"_s, 0);
        QSemaphore entered, release;
        whileKeeping = [&] {
            entered.release();
            release.acquire();
        };
        const auto unblock = qScopeGuard([&] {
            release.release();
            QThreadPool::globalInstance()->waitForDone();
            whileKeeping = {};
        });
        QVERIFY(QDir(directory.path()).removeRecursively());
        list.publish(id, std::move(target));
        QTRY_VERIFY(entered.available() > 0);
        list.cancel(id);
        release.release();
        QTRY_COMPARE(list.saving(), 0);
        QCOMPARE(list.rowCount(), 1);
        QCOMPARE(list.data(list.index(0), DownloadList::PhaseRole).toInt(),
                 int(DownloadList::Failed));
        QCOMPARE(list.data(list.index(0), DownloadList::PathRole).toString(),
                 shownPath(working, QDir::homePath()));
        QCOMPARE(readFile(working), QByteArray("complete"));
        QVERIFY(QDir(QFileInfo(working).absolutePath()).removeRecursively());
    }

    void heldCopyKeepsMainThreadAndRowAlive_data()
    {
        QTest::addColumn<int>("end");
        QTest::newRow("finish") << 0;
        QTest::newRow("cancel") << 1;
        QTest::newRow("retire") << 2;
        QTest::newRow("destroy owner") << 3;
    }
    void heldCopyKeepsMainThreadAndRowAlive()
    {
        QFETCH(int, end);
        QTemporaryDir directory;
        QSemaphore entered, release;
        std::atomic_bool first = true;
        std::atomic_bool worker = false;
        SaveCopyStep step = [&](qint64) {
            if (first.exchange(false)) {
                worker = QThread::currentThread() != QCoreApplication::instance()->thread();
                entered.release();
                if (worker)
                    release.acquire();
            }
        };
        forcePublicationCopy = true;
        const auto reset = qScopeGuard([] { forcePublicationCopy = false; });
        auto list = std::make_unique<DownloadList>(QStringList{directory.path()}, nullptr, step);
        auto target = std::get<SaveTarget>(SaveTarget::create(directory.path(), u"file.bin"_s));
        const QString staging = QFileInfo(target.workingPath()).absolutePath();
        const QString final = target.path();
        QVERIFY(writeFile(target.workingPath(), QByteArray(4 * 1024 * 1024, 'x')));
        const auto id = list->add({.fileName = u"file.bin"_s,
                                   .save = [final](const QString &, const QString &)
                                           -> std::variant<QString, SaveProblem> { return final; },
                                   .cancel = [] {}});
        list->save(id, u"file.bin"_s, 0);
        list->publish(id, std::move(target));
        const auto unblock = qScopeGuard([&] {
            release.release();
            QThreadPool::globalInstance()->waitForDone();
        });
        QTRY_VERIFY(entered.available() > 0);
        QVERIFY(worker);
        bool answered = false;
        QMetaObject::invokeMethod(this, [&] { answered = true; }, Qt::QueuedConnection);
        QTRY_VERIFY(answered);
        QCOMPARE(list->saving(), 1);
        QVERIFY(!QFileInfo::exists(final));
        if (end == 1)
            list->cancel(id);
        if (end == 2)
            list->retire();
        if (end == 3)
            list.reset();
        release.release();
        QTRY_VERIFY(!QFileInfo::exists(staging));
        if (end == 0) {
            QTRY_COMPARE(list->saving(), 0);
            QCOMPARE(readFile(final), QByteArray(4 * 1024 * 1024, 'x'));
            QCOMPARE(list->data(list->index(0), DownloadList::PhaseRole).toInt(),
                     int(DownloadList::Saved));
        } else {
            if (list)
                QTRY_COMPARE(list->rowCount(), 0);
            QVERIFY(!QFileInfo::exists(final));
        }
    }
};
QTEST_GUILESS_MAIN(TestSavePublications)
#include "tst_savepublications.moc"
