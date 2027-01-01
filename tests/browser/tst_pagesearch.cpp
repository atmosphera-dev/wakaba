// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pagesearch.h"

#include <QSignalSpy>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestPageSearch : public QObject
{
    Q_OBJECT

private:
    QStringList m_done;
    bool m_isPossible = true;

    PageSearch::Actions actions()
    {
        return {.isPossible = [this] { return m_isPossible; },
                .find = [this](const QString &words) { m_done << words; },
                .step = [this](bool forward) { m_done << (forward ? u"next"_s : u"previous"_s); },
                .stop = [this] { m_done << u"stop"_s; }};
    }

private slots:
    void init()
    {
        m_done.clear();
        m_isPossible = true;
    }

    void finds()
    {
        PageSearch search(actions());
        QSignalSpy begun(&search, &PageSearch::begun);
        QVERIFY(search.begin());
        QVERIFY(search.isActive());
        QCOMPARE(begun.size(), 1);
        search.setWords(u"cat"_s);
        search.found(7, 1, false);
        QCOMPARE(search.count(), 7);
        QVERIFY(!search.isFinished());
        search.found(12, 1, true);
        QCOMPARE(search.count(), 12);
        QCOMPARE(search.current(), 1);
        QVERIFY(search.isFinished());
        search.next();
        search.previous();
        // The same words again are no new search.
        search.setWords(u"cat"_s);
        QCOMPARE(m_done, QStringList({u"cat"_s, u"next"_s, u"previous"_s}));
    }

    void findsNothing()
    {
        PageSearch search(actions());
        search.begin();
        search.setWords(u"cat"_s);
        search.found(0, 1, true);
        QCOMPARE(search.count(), 0);
        QCOMPARE(search.current(), 0);
        QVERIFY(search.isFinished());
    }

    void withoutWords()
    {
        PageSearch search(actions());
        QSignalSpy begun(&search, &PageSearch::begun);
        search.next();
        QVERIFY(search.isActive());
        search.previous();
        QCOMPARE(begun.size(), 2);
        QCOMPARE(m_done, QStringList());

        search.setWords(u"cat"_s);
        search.found(3, 2, true);
        search.setWords({});
        QVERIFY(search.isActive());
        QCOMPARE(search.count(), 0);
        QCOMPARE(search.current(), 0);
        QVERIFY(!search.isFinished());
        // The engine was still at it.
        search.found(3, 3, true);
        QCOMPARE(search.count(), 0);
        QCOMPARE(m_done, QStringList({u"cat"_s, u"stop"_s}));
    }

    // The engine can only go on from a place once it has found that.
    void stepsWait()
    {
        PageSearch search(actions());
        QSignalSpy changed(&search, &PageSearch::changed);
        search.begin();
        search.setWords(u"cat"_s);
        search.next();
        search.next();
        search.found(5, 0, false);
        QCOMPARE(m_done, QStringList({u"cat"_s}));
        changed.clear();
        search.found(5, 1, true);
        QCOMPARE(m_done, QStringList({u"cat"_s, u"next"_s, u"next"_s}));
        // Nobody has to hear of the places in between.
        QCOMPARE(changed.size(), 0);
        search.found(5, 3, true);
        QCOMPARE(search.current(), 3);

        // There is nowhere to go.
        search.setWords(u"dog"_s);
        search.next();
        search.found(0, 0, true);
        QVERIFY(search.isFinished());
        search.setWords(u"cat"_s);
        m_done.clear();
        search.found(5, 1, true);
        QCOMPARE(search.current(), 1);
        QCOMPARE(m_done, QStringList());
    }

    void pageThatChanges()
    {
        PageSearch search(actions());
        search.begin();
        search.setWords(u"cat"_s);
        search.found(3, 1, true);
        m_done.clear();
        search.notePageChange();
        search.notePageChange();
        QCOMPARE(m_done, QStringList());
        search.previous();
        QCOMPARE(m_done, QStringList({u"cat"_s}));
        // What is shown stays until there is something better.
        QVERIFY(search.isFinished());
        QCOMPARE(search.count(), 3);
        search.found(4, 1, true);
        QCOMPARE(m_done, QStringList({u"cat"_s, u"previous"_s}));
        search.found(4, 4, true);
        QCOMPARE(search.count(), 4);
        m_done.clear();
        search.previous();
        QCOMPARE(m_done, QStringList({u"previous"_s}));
    }

    void askedForAgain()
    {
        PageSearch search(actions());
        QSignalSpy begun(&search, &PageSearch::begun);
        search.begin();
        search.setWords(u"cat"_s);
        QVERIFY(search.begin());
        QCOMPARE(begun.size(), 2);
        QCOMPARE(search.words(), u"cat"_s);
    }

    void endForgetsTheWords()
    {
        PageSearch search(actions());
        // Nothing to end.
        search.end();
        QCOMPARE(m_done, QStringList());
        search.begin();
        search.setWords(u"cat"_s);
        search.found(3, 1, true);
        search.end();
        QVERIFY(!search.isActive());
        QVERIFY(search.words().isEmpty());
        QCOMPARE(search.count(), 0);
        QCOMPARE(m_done, QStringList({u"cat"_s, u"stop"_s}));
        // Nobody asked for these.
        search.setWords(u"dog"_s);
        QVERIFY(search.words().isEmpty());
        QCOMPARE(m_done.size(), 2);
    }

    void withoutAPage()
    {
        PageSearch search(actions());
        m_isPossible = false;
        QVERIFY(!search.begin());
        search.next();
        QVERIFY(!search.isActive());
    }
};

QTEST_GUILESS_MAIN(TestPageSearch)
#include "tst_pagesearch.moc"
