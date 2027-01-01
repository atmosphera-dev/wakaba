// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "downloadlist.h"
#include "savefolders.h"

#include <QAbstractItemModelTester>
#include <QDir>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <memory>
#include <optional>
#include <utility>

using namespace wakaba;
using namespace Qt::StringLiterals;

using Phase = DownloadList::Phase;

class TestDownloadList : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    std::unique_ptr<DownloadList> m_list;
    std::unique_ptr<QAbstractItemModelTester> m_tester;
    // What the list asked the pages to do.
    QStringList m_calls;
    std::optional<SaveProblem> m_problem;

    DownloadList::Id add(const QString &name, qint64 size = -1)
    {
        return m_list->add({name, size,
                            [this, name](const QString &folder, const QString &safeName)
                                    -> std::variant<QString, SaveProblem> {
                                m_calls << u"save %1 as %2/%3"_s.arg(name, folder, safeName);
                                if (m_problem)
                                    return *m_problem;
                                return QString(folder + u'/' + safeName);
                            },
                            [this, name] { m_calls << u"cancel "_s + name; }});
    }

    QVariant value(int row, DownloadList::Role role) const
    {
        return m_list->data(m_list->index(row), role);
    }

    // The name and phase of every row.
    QList<std::pair<QString, Phase>> rows() const
    {
        QList<std::pair<QString, Phase>> result;
        for (int row = 0; row < m_list->rowCount(); ++row)
            result << std::pair(value(row, DownloadList::FileNameRole).toString(),
                                Phase(value(row, DownloadList::PhaseRole).toInt()));
        return result;
    }

    QStringList takeCalls() { return std::exchange(m_calls, {}); }

private slots:
    void retirementDiscardsFinishedAndPendingDataAndRefusesLateOffers()
    {
        const auto saved = add(u"finished.pdf"_s);
        m_list->save(saved, u"finished.pdf"_s, 0);
        m_list->setSaved(saved, u"/one/finished.pdf"_s);
        const auto saving = add(u"saving.pdf"_s);
        m_list->save(saving, u"saving.pdf"_s, 0);
        add(u"asking.pdf"_s);
        add(u"waiting.pdf"_s);
        takeCalls();
        m_list->retire();
        QCOMPARE(m_list->rowCount(), 0);
        QCOMPARE(m_list->saving(), 0);
        const auto cancelled = takeCalls();
        QCOMPARE(cancelled.size(), 3);
        QVERIFY(cancelled.contains(u"cancel saving.pdf"_s));
        QVERIFY(cancelled.contains(u"cancel asking.pdf"_s));
        QVERIFY(cancelled.contains(u"cancel waiting.pdf"_s));
        QCOMPARE(add(u"late.pdf"_s), 0);
        QCOMPARE(takeCalls(), QStringList{u"cancel late.pdf"_s});
        m_list->setSaved(saving, u"/one/late.pdf"_s);
        QCOMPARE(m_list->rowCount(), 0);
        m_list->retire();
        QVERIFY(takeCalls().isEmpty());
    }

    void init()
    {
        m_calls.clear();
        m_problem.reset();
        m_list = std::make_unique<DownloadList>(QStringList{m_dir.filePath(u"first"_s), u"/two"_s});
        m_tester = std::make_unique<QAbstractItemModelTester>(m_list.get());
    }

    void cleanup()
    {
        m_tester.reset();
        m_list.reset();
    }

    // The strip reads these names and numbers.
    void namesForTheStrip()
    {
        const auto names = m_list->roleNames().values();
        for (const char *name : {"downloadId", "phase", "fileName", "folders", "folder", "size",
                                 "progress", "path", "problem"})
            QVERIFY2(names.contains(name), name);
        QCOMPARE(int(DownloadList::Asking), 0);
        QCOMPARE(int(DownloadList::Saving), 1);
        QCOMPARE(int(DownloadList::Saved), 2);
        QCOMPARE(int(DownloadList::Failed), 3);
    }

    void asking()
    {
        const auto id = add(u"../a\u202e.pdf"_s, 2000);
        QCOMPARE(rows(), {std::pair(u"_a.pdf"_s, DownloadList::Asking)});
        QCOMPARE(value(0, DownloadList::IdRole).toLongLong(), id);
        QCOMPARE(value(0, DownloadList::FoldersRole).toStringList(),
                 QStringList({shownPath(m_dir.filePath(u"first"_s), QDir::homePath()), u"/two"_s}));
        QCOMPARE(value(0, DownloadList::FolderRole).toInt(), 0);
        QCOMPARE(value(0, DownloadList::SizeRole).toLongLong(), 2000);
        QCOMPARE(value(0, DownloadList::ProgressRole).toDouble(), -1);
        QCOMPARE(m_list->saving(), 0);
        QVERIFY(m_calls.isEmpty());
    }

    void saving()
    {
        QSignalSpy count(m_list.get(), &DownloadList::savingChanged);
        const auto id = add(u"a.pdf"_s);
        m_list->save(id, u"b/c.pdf"_s, 1);
        QCOMPARE(takeCalls(), {u"save a.pdf as /two/b_c.pdf"_s});
        QCOMPARE(rows().front().second, DownloadList::Saving);
        QCOMPARE(value(0, DownloadList::PathRole).toString(), u"/two/b_c.pdf"_s);
        QCOMPARE(m_list->saving(), 1);
        QCOMPARE(count.size(), 1);

        m_list->setProgress(id, 25, 100);
        QCOMPARE(value(0, DownloadList::ProgressRole).toDouble(), 0.25);
        m_list->setProgress(id, 300, 100);
        QCOMPARE(value(0, DownloadList::ProgressRole).toDouble(), 1);
        m_list->setProgress(id, 300, 0);
        QCOMPARE(value(0, DownloadList::ProgressRole).toDouble(), -1);

        m_list->setSaved(id, u"/two/b_c (1).pdf"_s);
        QCOMPARE(rows().front().second, DownloadList::Saved);
        QCOMPARE(value(0, DownloadList::PathRole).toString(), u"/two/b_c (1).pdf"_s);
        QCOMPARE(m_list->saving(), 0);
        QCOMPARE(count.size(), 2);

        m_list->dismiss(id);
        QCOMPARE(m_list->rowCount(), 0);
        QVERIFY(m_calls.isEmpty());
    }

    void failedPublicationNamesTheKeptCompleteFile()
    {
        const auto id = add(u"a.pdf"_s);
        m_list->save(id, u"a.pdf"_s, 0);
        const QString kept = u"/cache/downloads/kept/.download.part"_s;
        m_list->setFailed(id, SaveProblem::NotAllowed, kept);
        QCOMPARE(value(0, DownloadList::PhaseRole).toInt(), int(DownloadList::Failed));
        QCOMPARE(value(0, DownloadList::PathRole).toString(), kept);
        QVERIFY(value(0, DownloadList::ProblemRole).toString().contains(kept));
        QVERIFY(value(0, DownloadList::ProblemRole).toString().contains(u"complete file"));
    }

    void everyNewDestructiveWorkItemIsAnnounced()
    {
        QSignalSpy started(m_list.get(), &DownloadList::workStarted);
        const auto first = add(u"a.pdf"_s);
        QCOMPARE(started.size(), 1);
        const auto second = add(u"b.pdf"_s);
        QCOMPARE(m_list->rowCount(), 1);
        QCOMPARE(started.size(), 2);
        m_list->save(first, u"a.pdf"_s, 0);
        QCOMPARE(started.size(), 3);
        m_list->setProgress(first, 10, 100);
        m_list->setSaved(first, u"/saved/a.pdf"_s);
        QCOMPARE(started.size(), 3);
        m_list->save(second, u"b.pdf"_s, 0);
        QCOMPARE(started.size(), 4);
        m_list->cancel(second);
        QCOMPARE(started.size(), 4);
    }

    void saysWhatIsBeingSaved()
    {
        const auto first = add(u"a.pdf"_s);
        const auto second = add(u"b.pdf"_s);
        QVERIFY(m_list->savingNames().isEmpty());
        // As the kid called it, and not the site.
        m_list->save(first, u"homework.pdf"_s, 0);
        QCOMPARE(m_list->savingNames(), QStringList(u"homework.pdf"_s));
        m_list->save(second, u"b.pdf"_s, 0);
        QCOMPARE(m_list->savingNames(), QStringList({u"homework.pdf"_s, u"b.pdf"_s}));
        m_list->setSaved(first, u"/saved/homework.pdf"_s);
        QCOMPARE(m_list->savingNames(), QStringList(u"b.pdf"_s));
    }

    // Only the folder for downloads is made when it is missing.
    void missingFolder()
    {
        const QString other = m_dir.filePath(u"other"_s);
        m_list->save(add(u"a.pdf"_s), u"a.pdf"_s, 0);
        QVERIFY(QDir(m_dir.filePath(u"first"_s)).exists());
        const auto id = add(u"b.pdf"_s);
        m_list->addFolder(id, QUrl::fromLocalFile(other));
        m_list->save(id, u"b.pdf"_s, 2);
        QCOMPARE(takeCalls().size(), 2);
        QVERIFY(!QDir(other).exists());
    }

    void savingFails()
    {
        m_problem = SaveProblem::DiskFull;
        const auto id = add(u"a.pdf"_s);
        add(u"b.pdf"_s);
        m_list->save(id, u"a.pdf"_s, 0);
        QCOMPARE(rows(),
                 QList({std::pair(u"a.pdf"_s, DownloadList::Failed),
                        std::pair(u"b.pdf"_s, DownloadList::Asking)}));
        QCOMPARE(value(0, DownloadList::ProblemRole).toString(), describe(SaveProblem::DiskFull));
        QCOMPARE(m_list->saving(), 0);
        m_list->dismiss(id);
        QCOMPARE(m_list->rowCount(), 1);
    }

    void folderOfOnesOwn()
    {
        const auto id = add(u"a.pdf"_s);
        m_list->addFolder(id, QUrl::fromLocalFile(u"/three/"_s));
        QCOMPARE(value(0, DownloadList::FoldersRole).toStringList().value(2), u"/three"_s);
        QCOMPARE(value(0, DownloadList::FolderRole).toInt(), 2);
        m_list->addFolder(id, QUrl::fromLocalFile(u"/two"_s));
        QCOMPARE(value(0, DownloadList::FoldersRole).toStringList().size(), 3);
        QCOMPARE(value(0, DownloadList::FolderRole).toInt(), 1);
        m_list->addFolder(id, QUrl(u"https://example.org/"_s));
        QCOMPARE(value(0, DownloadList::FoldersRole).toStringList().size(), 3);

        // It is for this question only.
        m_list->cancel(id);
        add(u"b.pdf"_s);
        QCOMPARE(value(0, DownloadList::FoldersRole).toStringList().size(), 2);
        QCOMPARE(value(0, DownloadList::FolderRole).toInt(), 0);
    }

    void oneQuestionAtATime()
    {
        const auto a = add(u"a.pdf"_s);
        const auto b = add(u"b.pdf"_s);
        const auto c = add(u"c.pdf"_s);
        QCOMPARE(m_list->rowCount(), 1);
        QVERIFY(!m_list->isWaiting(a));
        QVERIFY(m_list->isWaiting(b));

        m_list->save(a, u"a.pdf"_s, 0);
        QCOMPARE(rows(),
                 QList({std::pair(u"a.pdf"_s, DownloadList::Saving),
                        std::pair(u"b.pdf"_s, DownloadList::Asking)}));
        QVERIFY(!m_list->isWaiting(b));
        m_list->cancel(b);
        QCOMPARE(rows(),
                 QList({std::pair(u"a.pdf"_s, DownloadList::Saving),
                        std::pair(u"c.pdf"_s, DownloadList::Asking)}));
        m_list->save(c, u"c.pdf"_s, 0);
        QCOMPARE(m_list->saving(), 2);
        m_list->setSaved(c, u"/c.pdf"_s);
        m_list->setSaved(a, u"/a.pdf"_s);
        QCOMPARE(rows(),
                 QList({std::pair(u"a.pdf"_s, DownloadList::Saved),
                        std::pair(u"c.pdf"_s, DownloadList::Saved)}));
    }

    void failing()
    {
        const auto a = add(u"a.pdf"_s);
        const auto b = add(u"b.pdf"_s);
        const auto c = add(u"c.pdf"_s);
        // Not asked yet, being asked, being saved.
        m_list->setFailed(c, SaveProblem::ConnectionLost);
        QCOMPARE(rows(),
                 QList({std::pair(u"a.pdf"_s, DownloadList::Asking),
                        std::pair(u"c.pdf"_s, DownloadList::Failed)}));
        m_list->setFailed(a, SaveProblem::SiteFailed);
        m_list->save(b, u"b.pdf"_s, 0);
        m_list->setFailed(b, SaveProblem::DiskFull);
        QCOMPARE(m_list->saving(), 0);
        QStringList problems;
        for (int row = 0; row < m_list->rowCount(); ++row)
            problems << value(row, DownloadList::ProblemRole).toString();
        QCOMPARE(problems,
                 QStringList({describe(SaveProblem::SiteFailed),
                              describe(SaveProblem::ConnectionLost),
                              describe(SaveProblem::DiskFull)}));
        QVERIFY(!takeCalls().contains(u"cancel a.pdf"_s));
    }

    void cancelling()
    {
        const auto a = add(u"a.pdf"_s);
        const auto b = add(u"b.pdf"_s);
        const auto c = add(u"c.pdf"_s);
        m_list->save(a, u"a.pdf"_s, 0);
        m_calls.clear();
        m_list->cancel(c);
        m_list->cancel(a);
        QCOMPARE(takeCalls(), QStringList({u"cancel c.pdf"_s, u"cancel a.pdf"_s}));
        QCOMPARE(rows(), {std::pair(u"b.pdf"_s, DownloadList::Asking)});
        // Its page may still tell something about it.
        m_list->setProgress(a, 1, 2);
        m_list->setSaved(a, u"/a.pdf"_s);
        m_list->setFailed(a, SaveProblem::Other);
        m_list->setFailed(c, SaveProblem::Other);
        QCOMPARE(m_list->rowCount(), 1);
        m_list->cancel(b);
        QCOMPARE(m_list->rowCount(), 0);
        QCOMPARE(takeCalls(), {u"cancel b.pdf"_s});
    }

    // After saying no twice, and only for the page that asks.
    void pageThatKeepsAsking()
    {
        const auto source = std::make_shared<DownloadList::Source>();
        const auto offer = [&](const QString &name,
                               const std::shared_ptr<DownloadList::Source> &from) {
            return m_list->add({name, -1,
                                [](const QString &, const QString &safeName)
                                        -> std::variant<QString, SaveProblem> { return safeName; },
                                [this, name] { m_calls << u"cancel "_s + name; }, from});
        };
        const auto canStop = [&] { return value(0, DownloadList::CanStopRole).toBool(); };
        m_list->cancel(offer(u"1"_s, source));
        const auto second = offer(u"2"_s, source);
        QVERIFY(!canStop());
        // Saying yes makes up for it. Changing one's mind later is no refusal.
        m_list->save(second, u"2"_s, 0);
        m_list->cancel(second);
        m_list->cancel(offer(u"3"_s, source));
        const auto fourth = offer(u"4"_s, source);
        const auto fifth = offer(u"5"_s, source);
        QVERIFY(!canStop());
        m_list->cancel(fourth);
        QVERIFY(canStop());
        const auto other = std::make_shared<DownloadList::Source>();
        const auto sixth = offer(u"6"_s, source);
        const auto seventh = offer(u"7"_s, other);
        m_calls.clear();
        m_list->stopAsking(fifth);
        QCOMPARE(takeCalls(), QStringList({u"cancel 6"_s, u"cancel 5"_s}));
        QVERIFY(source->stopped);
        QVERIFY(!m_list->isWaiting(sixth));
        // Another page is asked about as before.
        QCOMPARE(rows(), {std::pair(u"7"_s, DownloadList::Asking)});
        QVERIFY(!canStop());
        m_list->cancel(seventh);
        QVERIFY(!other->stopped);

        // One without a page can't be stopped, only cancelled.
        const auto single = add(u"a.pdf"_s);
        QVERIFY(!canStop());
        m_list->stopAsking(single);
        QCOMPARE(m_list->rowCount(), 0);
    }

    void cancellingAll()
    {
        const auto a = add(u"a.pdf"_s);
        m_list->save(a, u"a.pdf"_s, 0);
        const auto b = add(u"b.pdf"_s);
        m_list->save(b, u"b.pdf"_s, 0);
        m_list->setSaved(b, u"/b.pdf"_s);
        add(u"c.pdf"_s);
        add(u"d.pdf"_s);
        m_calls.clear();
        QSignalSpy shown(m_list.get(), &DownloadList::rowsInserted);
        m_list->cancelAll();
        QCOMPARE(rows(), {std::pair(u"b.pdf"_s, DownloadList::Saved)});
        m_calls.sort();
        QCOMPARE(takeCalls(),
                 QStringList({u"cancel a.pdf"_s, u"cancel c.pdf"_s, u"cancel d.pdf"_s}));
        QCOMPARE(shown.size(), 0);
        QCOMPARE(m_list->saving(), 0);
    }

    void answersThatDoNotFit()
    {
        const auto id = add(u"a.pdf"_s);
        m_list->save(id, u"a.pdf"_s, 2);
        m_list->save(id, u"a.pdf"_s, -1);
        m_list->save(id + 1, u"a.pdf"_s, 0);
        m_list->dismiss(id);
        m_list->setSaved(id, u"/a.pdf"_s);
        QCOMPARE(rows().front().second, DownloadList::Asking);
        QVERIFY(m_calls.isEmpty());
        m_list->save(id, u"a.pdf"_s, 0);
        m_list->save(id, u"b.pdf"_s, 0);
        m_list->dismiss(id);
        QCOMPARE(takeCalls().size(), 1);
        m_list->setSaved(id, u"/a.pdf"_s);
        m_list->cancel(id);
        m_list->cancel(id + 1);
        QCOMPARE(m_list->rowCount(), 1);
        QVERIFY(m_calls.isEmpty());
    }

    void destroying()
    {
        const auto a = add(u"a.pdf"_s);
        m_list->save(a, u"a.pdf"_s, 0);
        m_list->setSaved(a, u"/a.pdf"_s);
        const auto b = add(u"b.pdf"_s);
        m_list->save(b, u"b.pdf"_s, 0);
        add(u"c.pdf"_s);
        add(u"d.pdf"_s);
        m_calls.clear();
        m_tester.reset();
        m_list.reset();
        m_calls.sort();
        QCOMPARE(m_calls, QStringList({u"cancel b.pdf"_s, u"cancel c.pdf"_s, u"cancel d.pdf"_s}));
    }

    void everyProblemHasItsSentence()
    {
        QStringList sentences;
        for (int problem = 0; problem <= int(SaveProblem::Other); ++problem)
            sentences << describe(SaveProblem(problem));
        QVERIFY(!sentences.contains(QString()));
        QCOMPARE(sentences.removeDuplicates(), 0);
    }
};

QTEST_GUILESS_MAIN(TestDownloadList)
#include "tst_downloadlist.moc"
