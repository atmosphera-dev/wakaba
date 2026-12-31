// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "altkey.h"

#include <QSignalSpy>
#include <QTest>
#include <QWindow>

using namespace wakaba;

namespace {

// Counts the presses that get through to a window.
class KeyWindow : public QWindow
{
public:
    int presses = 0;

protected:
    void keyPressEvent(QKeyEvent *) override { ++presses; }
};

} // namespace

class TestAltKey : public QObject
{
    Q_OBJECT

private slots:
    void onlyWhileWatching()
    {
        KeyWindow window;
        AltKey alt;
        QTest::keyPress(&window, Qt::Key_Alt);
        QVERIFY(!alt.isHeld());
        QCOMPARE(window.presses, 1);
        QTest::keyRelease(&window, Qt::Key_Alt);

        alt.setWatching(true);
        QSignalSpy changed(&alt, &AltKey::heldChanged);
        QTest::keyPress(&window, Qt::Key_Alt);
        QVERIFY(alt.isHeld());
        // A menu of Qt would close.
        QCOMPARE(window.presses, 1);
        // Everything else gets through, also with Alt. QTest would let go of that afterwards.
        QKeyEvent down(QEvent::KeyPress, Qt::Key_Down, Qt::AltModifier);
        QCoreApplication::sendEvent(&window, &down);
        QCOMPARE(window.presses, 2);
        QVERIFY(alt.isHeld());
        QTest::keyRelease(&window, Qt::Key_Alt);
        QVERIFY(!alt.isHeld());
        QCOMPARE(changed.size(), 2);
    }

    void staysAsItWasAfterwards()
    {
        KeyWindow window;
        AltKey alt;
        alt.setWatching(true);
        QTest::keyPress(&window, Qt::Key_Alt);
        alt.setWatching(false);
        QTest::keyRelease(&window, Qt::Key_Alt);
        QVERIFY(alt.isHeld());
        // The next time it is asked anew.
        QTest::keyClick(&window, Qt::Key_A);
        alt.setWatching(true);
        QVERIFY(!alt.isHeld());
    }

    // Another program has the keyboard, and hears instead that Alt is let go.
    void letGoElsewhere()
    {
        KeyWindow window;
        AltKey alt;
        alt.setWatching(true);
        QTest::keyPress(&window, Qt::Key_Alt);
        QVERIFY(alt.isHeld());
        QFocusEvent out(QEvent::FocusOut);
        QCoreApplication::sendEvent(&window, &out);
        QVERIFY(!alt.isHeld());
    }
};

QTEST_MAIN(TestAltKey)
#include "tst_altkey.moc"
