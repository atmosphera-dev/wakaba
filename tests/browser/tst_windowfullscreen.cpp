// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "windowfullscreen.h"

#include <QSignalSpy>
#include <QTest>

using namespace wakaba;

class TestWindowFullScreen : public QObject
{
    Q_OBJECT

private slots:
    void keyGoesThereAndBack_data() { states(); }
    void keyGoesThereAndBack()
    {
        QFETCH(Qt::WindowStates, before);
        QWindow window;
        window.setWindowStates(before);
        WindowFullScreen full;
        full.setTarget(&window);
        full.toggle();
        QCOMPARE(window.windowStates(), before | Qt::WindowFullScreen);
        full.toggle();
        QCOMPARE(window.windowStates(), before);
    }

    void pageGivesTheWindowBack_data() { states(); }
    void pageGivesTheWindowBack()
    {
        QFETCH(Qt::WindowStates, before);
        QWindow window;
        window.setWindowStates(before);
        WindowFullScreen full;
        full.setTarget(&window);
        QSignalSpy wanted(&full, &WindowFullScreen::pageEndWanted);
        full.setByPage(true);
        QCOMPARE(window.windowStates(), before | Qt::WindowFullScreen);
        full.setByPage(false);
        QCOMPARE(window.windowStates(), before);
        QCOMPARE(wanted.size(), 0);
    }

    void pageInAWindowThatWasFull()
    {
        QWindow window;
        WindowFullScreen full;
        full.setTarget(&window);
        full.toggle();
        full.setByPage(true);
        full.setByPage(false);
        QVERIFY(window.windowStates().testFlag(Qt::WindowFullScreen));
        full.toggle();
        QVERIFY(!window.windowStates().testFlag(Qt::WindowFullScreen));
    }

    void keyEndsThePageFirst()
    {
        QWindow window;
        WindowFullScreen full;
        full.setTarget(&window);
        connect(&full, &WindowFullScreen::pageEndWanted, &full, [&] { full.setByPage(false); });
        full.toggle();
        full.setByPage(true);
        full.toggle();
        QVERIFY(!full.isByPage());
        // With its bars, as before.
        QVERIFY(window.windowStates().testFlag(Qt::WindowFullScreen));
    }

    void desktopEndsIt()
    {
        QWindow window;
        WindowFullScreen full;
        full.setTarget(&window);
        window.show();
        connect(&full, &WindowFullScreen::pageEndWanted, &full, [&] { full.setByPage(false); });
        full.setByPage(true);
        QCOMPARE(window.visibility(), QWindow::FullScreen);
        window.showNormal();
        QVERIFY(!full.isByPage());
        QCOMPARE(window.visibility(), QWindow::Windowed);
    }

private:
    static void states()
    {
        QTest::addColumn<Qt::WindowStates>("before");
        QTest::newRow("normal") << Qt::WindowStates();
        QTest::newRow("maximized") << Qt::WindowStates(Qt::WindowMaximized);
    }
};

QTEST_MAIN(TestWindowFullScreen)
#include "tst_windowfullscreen.moc"
