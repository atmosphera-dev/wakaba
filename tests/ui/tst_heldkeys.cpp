// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "altkey.h"
#include "heldkeys.h"
#include "otherplacekey.h"

#include <QSignalSpy>
#include <QTest>
#include <QWindow>

using namespace wakaba;

namespace {

// Counts what gets through to a window.
class KeyWindow : public QWindow
{
public:
    int presses = 0;
    int releases = 0;

protected:
    void keyPressEvent(QKeyEvent *) override { ++presses; }
    void keyReleaseEvent(QKeyEvent *) override { ++releases; }
};

// The places of these keys on a usual keyboard.
constexpr quint32 alt = 64;
constexpr quint32 super = 133;
constexpr quint32 shift = 50;

void send(QWindow &window, QEvent::Type type, int key, quint32 place)
{
    QKeyEvent event(type, key, Qt::NoModifier, place, 0, 0);
    QCoreApplication::sendEvent(&window, &event);
}

} // namespace

class TestHeldKeys : public QObject
{
    Q_OBJECT

private slots:
    void init() { HeldKeys::instance().look(); }

    void onlyLooks_data()
    {
        QTest::addColumn<int>("key");
        QTest::newRow("Alt") << int(Qt::Key_Alt);
        QTest::newRow("Super") << int(Qt::Key_Meta);
        QTest::newRow("left Super") << int(Qt::Key_Super_L);
        QTest::newRow("right Super") << int(Qt::Key_Super_R);
    }

    void onlyLooks()
    {
        QFETCH(int, key);
        KeyWindow window;
        OtherPlaceKey other;
        QSignalSpy changed(&other, &OtherPlaceKey::heldChanged);
        send(window, QEvent::KeyPress, key, 7);
        QVERIFY(other.isHeld());
        QCOMPARE(window.presses, 1);
        send(window, QEvent::KeyRelease, key, 7);
        QVERIFY(!other.isHeld());
        QCOMPARE(window.releases, 1);
        QCOMPARE(changed.size(), 2);
    }

    void otherKeysChangeNothing()
    {
        KeyWindow window;
        OtherPlaceKey other;
        for (const int key : {Qt::Key_Shift, Qt::Key_Control, Qt::Key_AltGr, Qt::Key_A}) {
            send(window, QEvent::KeyPress, key, 7);
            QVERIFY(!other.isHeld());
            send(window, QEvent::KeyRelease, key, 7);
        }
        send(window, QEvent::KeyPress, Qt::Key_Alt, alt);
        send(window, QEvent::KeyPress, Qt::Key_Return, 36);
        send(window, QEvent::KeyRelease, Qt::Key_Return, 36);
        QVERIFY(other.isHeld());
    }

    // With Shift the same key has another name.
    void withShift()
    {
        KeyWindow window;
        OtherPlaceKey other;
        send(window, QEvent::KeyPress, Qt::Key_Alt, alt);
        send(window, QEvent::KeyPress, Qt::Key_Shift, shift);
        send(window, QEvent::KeyRelease, Qt::Key_Meta, alt);
        QVERIFY(!other.isHeld());
        send(window, QEvent::KeyPress, Qt::Key_Meta, alt);
        QVERIFY(other.isHeld());
        send(window, QEvent::KeyRelease, Qt::Key_Shift, shift);
        send(window, QEvent::KeyRelease, Qt::Key_Alt, alt);
        QVERIFY(!other.isHeld());
    }

    void oneOfTwo()
    {
        KeyWindow window;
        OtherPlaceKey other;
        send(window, QEvent::KeyPress, Qt::Key_Alt, alt);
        send(window, QEvent::KeyPress, Qt::Key_Meta, super);
        send(window, QEvent::KeyRelease, Qt::Key_Meta, super);
        QVERIFY(other.isHeld() && HeldKeys::instance().isAltHeld());
        send(window, QEvent::KeyRelease, Qt::Key_Alt, alt);
        QVERIFY(!other.isHeld());
    }

    // Both were pressed before the window got the keyboard.
    void oneOfTwoFromBefore_data()
    {
        QTest::addColumn<int>("first");
        QTest::addColumn<int>("second");
        QTest::newRow("Alt first") << int(Qt::Key_Alt) << int(Qt::Key_Super_L);
        QTest::newRow("Super first") << int(Qt::Key_Super_L) << int(Qt::Key_Alt);
        QTest::newRow("Meta first") << int(Qt::Key_Meta) << int(Qt::Key_Alt);
    }

    void oneOfTwoFromBefore()
    {
        QFETCH(int, first);
        QFETCH(int, second);
        KeyWindow window;
        OtherPlaceKey other;
        QTest::keyPress(&window, Qt::Key_A, Qt::AltModifier | Qt::MetaModifier);
        HeldKeys::instance().look();
        const bool isKnown =
                QGuiApplication::queryKeyboardModifiers() == (Qt::AltModifier | Qt::MetaModifier);
        QTest::keyRelease(&window, Qt::Key_A);
        if (!isKnown)
            QSKIP("This platform asks the real keyboard");
        QVERIFY(other.isHeld());
        send(window, QEvent::KeyRelease, first, 7);
        QVERIFY(other.isHeld());
        QCOMPARE(HeldKeys::instance().isAltHeld(), first != Qt::Key_Alt);
        send(window, QEvent::KeyRelease, second, 8);
        QVERIFY(!other.isHeld());
    }

    void letGoElsewhere()
    {
        KeyWindow window;
        OtherPlaceKey other;
        send(window, QEvent::KeyPress, Qt::Key_Alt, alt);
        QVERIFY(other.isHeld());
        QFocusEvent out(QEvent::FocusOut);
        QCoreApplication::sendEvent(&window, &out);
        QVERIFY(!other.isHeld());
        // That of an item in the window is none.
        send(window, QEvent::KeyPress, Qt::Key_Alt, alt);
        QObject item;
        QFocusEvent inside(QEvent::FocusOut);
        QCoreApplication::sendEvent(&item, &inside);
        QVERIFY(other.isHeld());
    }

    // The menu of a page takes Alt from all others while it is open.
    void besideAMenu()
    {
        KeyWindow window;
        OtherPlaceKey other;
        AltKey menu;
        send(window, QEvent::KeyPress, Qt::Key_Alt, alt);
        QCOMPARE(window.presses, 1);
        menu.setWatching(true);
        // It asks the keyboard, which doesn't know of this test.
        send(window, QEvent::KeyPress, Qt::Key_Alt, alt);
        QCOMPARE(window.presses, 1);
        QVERIFY(menu.isHeld() && other.isHeld());
        send(window, QEvent::KeyRelease, Qt::Key_Alt, alt);
        QCOMPARE(window.releases, 0);
        QVERIFY(!menu.isHeld() && !other.isHeld());
        // Super stays with everybody.
        send(window, QEvent::KeyPress, Qt::Key_Meta, super);
        QCOMPARE(window.presses, 2);
        QVERIFY(!menu.isHeld() && other.isHeld());
        send(window, QEvent::KeyRelease, Qt::Key_Meta, super);
        menu.setWatching(false);
        send(window, QEvent::KeyPress, Qt::Key_Alt, alt);
        QCOMPARE(window.presses, 3);
        QVERIFY(!menu.isHeld());
    }

    // Two menus, or one that goes away while it is open.
    void takingEndsWithTheLastOne()
    {
        KeyWindow window;
        {
            AltKey first;
            first.setWatching(true);
            {
                AltKey second;
                second.setWatching(true);
            }
            send(window, QEvent::KeyPress, Qt::Key_Alt, alt);
            QCOMPARE(window.presses, 0);
        }
        send(window, QEvent::KeyPress, Qt::Key_Alt, alt);
        QCOMPARE(window.presses, 1);
    }
};

QTEST_MAIN(TestHeldKeys)
#include "tst_heldkeys.moc"
