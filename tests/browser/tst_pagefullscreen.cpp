// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pagefullscreen.h"

#include <QSignalSpy>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestPageFullScreen : public QObject
{
    Q_OBJECT

private:
    int m_left = 0;
    bool m_isPossible = true;

    PageFullScreen::Actions actions()
    {
        return {.isPossible = [this] { return m_isPossible; },
                .site = [] { return u"films.example"_s; },
                .leave = [this] { ++m_left; }};
    }

private slots:
    void init()
    {
        m_left = 0;
        m_isPossible = true;
    }

    void onceForEachUse()
    {
        PageFullScreen full(actions());
        QSignalSpy entered(&full, &PageFullScreen::entered);
        full.pageChanged(true);
        QVERIFY(!full.isActive());
        QCOMPARE(m_left, 1);

        full.noteUse();
        full.pageChanged(true);
        QVERIFY(full.isActive());
        QCOMPARE(full.site(), u"films.example"_s);
        QCOMPARE(entered.size(), 1);
        full.pageChanged(false);
        QVERIFY(!full.isActive());
        QVERIFY(full.site().isEmpty());
        QCOMPARE(m_left, 1);

        // It tries again without being asked to.
        full.pageChanged(true);
        QVERIFY(!full.isActive());
        QCOMPARE(m_left, 2);
        full.noteUse();
        full.pageChanged(true);
        QCOMPARE(entered.size(), 2);
    }

    void onlyWhereItIsSeen()
    {
        PageFullScreen full(actions());
        m_isPossible = false;
        full.noteUse();
        full.pageChanged(true);
        QVERIFY(!full.isActive());
        QCOMPARE(m_left, 1);
        // That click is over.
        m_isPossible = true;
        full.pageChanged(true);
        QVERIFY(!full.isActive());
    }

    void endsWithoutThePage()
    {
        PageFullScreen full(actions());
        full.leave();
        QCOMPARE(m_left, 0);
        full.noteUse();
        full.pageChanged(true);
        bool wasActive = true;
        connect(&full, &PageFullScreen::changed, &full, [&] { wasActive = full.isActive(); });
        full.leave();
        QVERIFY(!wasActive);
        QCOMPARE(m_left, 1);
        // The page agrees later.
        full.pageChanged(false);
        QCOMPARE(m_left, 1);
    }
};

QTEST_GUILESS_MAIN(TestPageFullScreen)
#include "tst_pagefullscreen.moc"
