// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "inputmapping.h"

#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QTest>
#include <QTextCharFormat>
#include <QWheelEvent>

using namespace wakaba;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace {

QKeyEvent press(int key, quint32 scanCode, const QString &text = {},
                Qt::KeyboardModifiers modifiers = Qt::NoModifier, bool repeated = false)
{
    return QKeyEvent(QEvent::KeyPress, key, modifiers, scanCode, 0, 0, text, repeated);
}

QWheelEvent wheel(const QPoint &pixels, const QPoint &angle)
{
    return QWheelEvent(QPointF(10.7, 20.2), QPointF(), pixels, angle, Qt::NoButton, Qt::NoModifier,
                       Qt::NoScrollPhase, false);
}

} // namespace

class TestInputMapping : public QObject
{
    Q_OBJECT

private slots:
    void pendingReplacementsKeepWholeEventsUntilTheirBaseArrives()
    {
        PendingInputMethods pending;
        Composition replacement;
        replacement.commit = u"X"_s;
        replacement.replacementStart = -1;
        replacement.replacementLength = 1;
        replacement.preedit = u"next"_s;
        replacement.selection = CefRange(2, 2);
        pending.append(replacement);
        Composition following;
        following.commit = u"Y"_s;
        pending.append(following);
        const auto unknown = CefRange::InvalidRange();
        QVERIFY(!pending.take(unknown, unknown, false));
        QVERIFY(!pending.take(CefRange(4, 4), unknown, true));
        const auto ready = pending.take(CefRange(4, 4), CefRange(4, 6), true);
        QVERIFY(ready);
        QCOMPARE(ready->input.commit, u"X"_s);
        QCOMPARE(ready->input.preedit, u"next"_s);
        QCOMPARE(ready->input.selection, CefRange(2, 2));
        QCOMPARE(ready->edits.replacement, CefRange(3, 6));
        const auto next = pending.take(unknown, unknown, false);
        QVERIFY(next);
        QCOMPARE(next->input.commit, u"Y"_s);
        QVERIFY(!pending.take(unknown, unknown, false));
        pending.append(replacement);
        pending.clear();
        QVERIFY(!pending.take(CefRange(4, 4), unknown, false));
        // One that never gets its base doesn't hold up the next.
        QVERIFY(pending.isEmpty());
        pending.dropFirst();
        pending.append(replacement);
        pending.append(following);
        QVERIFY(!pending.take(unknown, unknown, false));
        pending.dropFirst();
        QVERIFY(!pending.isEmpty());
        const auto afterDropped = pending.take(unknown, unknown, false);
        QVERIFY(afterDropped);
        QCOMPARE(afterDropped->input.commit, u"Y"_s);
        QVERIFY(pending.isEmpty());
        Composition composingOnly;
        composingOnly.replacementStart = -1;
        composingOnly.preedit = u"preedit only"_s;
        pending.append(composingOnly);
        const auto preeditOnly = pending.take(unknown, unknown, false);
        QVERIFY(preeditOnly);
        QCOMPARE(preeditOnly->input.preedit, u"preedit only"_s);
    }

    void flags()
    {
        QCOMPARE(eventFlags(Qt::NoModifier, Qt::NoButton), uint32_t(EVENTFLAG_NONE));
        QCOMPARE(eventFlags(Qt::ShiftModifier | Qt::ControlModifier, Qt::LeftButton),
                 uint32_t(EVENTFLAG_SHIFT_DOWN | EVENTFLAG_CONTROL_DOWN
                          | EVENTFLAG_LEFT_MOUSE_BUTTON));
        QCOMPARE(eventFlags(Qt::AltModifier | Qt::MetaModifier | Qt::GroupSwitchModifier,
                            Qt::MiddleButton | Qt::RightButton),
                 uint32_t(EVENTFLAG_ALT_DOWN | EVENTFLAG_COMMAND_DOWN | EVENTFLAG_ALTGR_DOWN
                          | EVENTFLAG_MIDDLE_MOUSE_BUTTON | EVENTFLAG_RIGHT_MOUSE_BUTTON));
    }

    void mousePositionIsRoundedDown()
    {
        const CefMouseEvent event = mouseEvent({3.9, -0.1}, Qt::NoModifier, Qt::NoButton);
        QCOMPARE(event.x, 3);
        QCOMPARE(event.y, -1);
    }

    void mouseButtons()
    {
        QCOMPARE(mouseButton(Qt::LeftButton), MBT_LEFT);
        QCOMPARE(mouseButton(Qt::MiddleButton), MBT_MIDDLE);
        QCOMPARE(mouseButton(Qt::RightButton), MBT_RIGHT);
        QVERIFY(!mouseButton(Qt::BackButton));
    }

    void wheelNotch()
    {
        const auto step = wheelStep(wheel({}, {0, -120}));
        QVERIFY(step);
        QCOMPARE(step->delta, QPoint(0, -120));
        QCOMPARE(step->event.x, 10);
        QCOMPARE(step->event.y, 20);
        QVERIFY(!(step->event.modifiers & EVENTFLAG_PRECISION_SCROLLING_DELTA));
    }

    void touchpad()
    {
        const auto step = wheelStep(wheel({3, -7}, {24, -56}));
        QVERIFY(step);
        QCOMPARE(step->delta, QPoint(3, -7));
        QVERIFY(step->event.modifiers & EVENTFLAG_PRECISION_SCROLLING_DELTA);
    }

    void touchpadGestureEnd() { QVERIFY(!wheelStep(wheel({}, {}))); }

    void keyCodes_data()
    {
        QTest::addColumn<int>("key");
        QTest::addColumn<quint32>("scanCode");
        QTest::addColumn<Qt::KeyboardModifiers>("modifiers");
        QTest::addColumn<int>("code");

        const auto row = [](const char *name, int key, quint32 scanCode, int code,
                            Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
            QTest::newRow(name) << key << scanCode << modifiers << code;
        };
        row("letter", Qt::Key_A, 38, 'A');
        row("letter in the French layout", Qt::Key_A, 24, 'A');
        row("Cyrillic letter", 0x0424, 38, 'A');
        row("digit", Qt::Key_5, 14, '5');
        row("sign on a digit key", Qt::Key_Percent, 14, '5', Qt::ShiftModifier);
        row("semicolon", Qt::Key_Semicolon, 47, 0xba);
        row("Backspace", Qt::Key_Backspace, 22, 0x08);
        row("Enter", Qt::Key_Return, 36, 0x0d);
        row("keypad Enter", Qt::Key_Enter, 104, 0x0d, Qt::KeypadModifier);
        row("Shift+Tab", Qt::Key_Backtab, 23, 0x09, Qt::ShiftModifier);
        row("Left", Qt::Key_Left, 113, 0x25);
        row("Delete", Qt::Key_Delete, 119, 0x2e);
        row("F1", Qt::Key_F1, 67, 0x70);
        row("F12", Qt::Key_F12, 96, 0x7b);
        row("keypad digit", Qt::Key_7, 79, 0x67, Qt::KeypadModifier);
        row("keypad Home", Qt::Key_Home, 79, 0x24, Qt::KeypadModifier);
        row("keypad plus", Qt::Key_Plus, 86, 0x6b, Qt::KeypadModifier);
        row("unknown", Qt::Key_unknown, 0, 0);
    }

    void keyCodes()
    {
        QFETCH(int, key);
        QFETCH(quint32, scanCode);
        QFETCH(Qt::KeyboardModifiers, modifiers);
        QTEST(windowsKeyCode(press(key, scanCode, {}, modifiers)), "code");
    }

    void typedKey()
    {
        const KeyInput input = keyInput(press(Qt::Key_A, 38, u"A"_s, Qt::ShiftModifier));
        QCOMPARE(input.events.size(), 2);
        QCOMPARE(input.events[0].type, KEYEVENT_RAWKEYDOWN);
        QCOMPARE(input.events[0].windows_key_code, 'A');
        QCOMPARE(input.events[0].native_key_code, 38);
        QCOMPARE(input.events[0].modifiers, uint32_t(EVENTFLAG_SHIFT_DOWN));
        QCOMPARE(input.events[1].type, KEYEVENT_CHAR);
        QCOMPARE(input.events[1].character, u'A');
        QVERIFY(input.text.isEmpty());
    }

    void typedCharacters_data()
    {
        QTest::addColumn<int>("key");
        QTest::addColumn<QString>("text");
        QTest::addColumn<Qt::KeyboardModifiers>("modifiers");
        QTest::addColumn<QString>("typed");

        const Qt::KeyboardModifiers none = Qt::NoModifier;
        QTest::newRow("Cyrillic") << 0x041b << u"л"_s << none << u"л"_s;
        QTest::newRow("Enter") << int(Qt::Key_Return) << u"\r"_s << none << u"\r"_s;
        QTest::newRow("keypad Enter") << int(Qt::Key_Enter) << u"\n"_s << none << u"\r"_s;
        QTest::newRow("Backspace") << int(Qt::Key_Backspace) << u"\b"_s << none << QString();
        QTest::newRow("Escape") << int(Qt::Key_Escape) << u"\x1b"_s << none << QString();
        QTest::newRow("Tab") << int(Qt::Key_Tab) << u"\t"_s << none << QString();
        QTest::newRow("Delete") << int(Qt::Key_Delete) << u"\x7f"_s << none << QString();
        QTest::newRow("arrow") << int(Qt::Key_Left) << QString() << none << QString();
        QTest::newRow("Ctrl+C") << int(Qt::Key_C) << u"\x03"_s
                                << Qt::KeyboardModifiers(Qt::ControlModifier) << QString();
        QTest::newRow("Alt+C") << int(Qt::Key_C) << u"c"_s << Qt::KeyboardModifiers(Qt::AltModifier)
                               << QString();
    }

    void typedCharacters()
    {
        QFETCH(int, key);
        QFETCH(QString, text);
        QFETCH(Qt::KeyboardModifiers, modifiers);
        QString typed;
        for (const CefKeyEvent &event : keyInput(press(key, 0, text, modifiers)).events) {
            if (event.type == KEYEVENT_CHAR)
                typed += QChar(event.character);
        }
        QTEST(typed, "typed");
    }

    void textOfSeveralUnits()
    {
        const KeyInput input = keyInput(press(0, 0, u"😀"_s));
        QCOMPARE(input.events.size(), 1);
        QCOMPARE(input.text, u"😀"_s);
    }

    void releasedKey()
    {
        const QKeyEvent event(QEvent::KeyRelease, Qt::Key_A, Qt::NoModifier, 38, 0, 0, u"a"_s);
        const KeyInput input = keyInput(event);
        QCOMPARE(input.events.size(), 1);
        QCOMPARE(input.events[0].type, KEYEVENT_KEYUP);
    }

    void heldKey()
    {
        const KeyInput again = keyInput(press(Qt::Key_A, 38, u"a"_s, Qt::NoModifier, true));
        QCOMPARE(again.events.size(), 2);
        QVERIFY(again.events[0].modifiers & EVENTFLAG_IS_REPEAT);

        const QKeyEvent release(QEvent::KeyRelease, Qt::Key_A, Qt::NoModifier, 38, 0, 0, u"a"_s,
                                true);
        QVERIFY(keyInput(release).events.empty());
    }

    void keySidesAndKeypad()
    {
        const auto flagsOf = [](const QKeyEvent &event) {
            return keyInput(event).events.front().modifiers;
        };
        QCOMPARE(flagsOf(press(Qt::Key_Shift, 50)),
                 uint32_t(EVENTFLAG_SHIFT_DOWN | EVENTFLAG_IS_LEFT));
        QCOMPARE(flagsOf(press(Qt::Key_Shift, 62)),
                 uint32_t(EVENTFLAG_SHIFT_DOWN | EVENTFLAG_IS_RIGHT));
        QCOMPARE(flagsOf(press(Qt::Key_1, 87, u"1"_s, Qt::KeypadModifier)),
                 uint32_t(EVENTFLAG_IS_KEY_PAD));
    }

    void committedText()
    {
        QInputMethodEvent event;
        event.setCommitString(u"日本"_s);
        const Composition result = composition(event);
        QCOMPARE(result.commit, u"日本"_s);
        QVERIFY(result.preedit.isEmpty());
        QVERIFY(result.underlines.empty());
    }

    void composedText()
    {
        QTextCharFormat plain;
        plain.setFontUnderline(true);
        QTextCharFormat active;
        active.setBackground(QColor(0x10, 0x20, 0x30));
        const QInputMethodEvent event(u"にほん"_s,
                                      {
                                              {QInputMethodEvent::Cursor, 1, 1, {}},
                                              {QInputMethodEvent::TextFormat, 0, 2, plain},
                                              {QInputMethodEvent::TextFormat, 2, 1, active},
                                      });
        const Composition result = composition(event);
        QCOMPARE(result.preedit, u"にほん"_s);
        QVERIFY(result.selection == CefRange(1, 1));
        QCOMPARE(result.underlines.size(), 2);
        QVERIFY(CefRange(result.underlines[0].range) == CefRange(0, 2));
        QVERIFY(!result.underlines[0].thick);
        QVERIFY(CefRange(result.underlines[1].range) == CefRange(2, 3));
        QVERIFY(result.underlines[1].thick);
        QCOMPARE(result.underlines[1].background_color, 0xff102030);
    }

    void composedTextWithoutAttributes()
    {
        const Composition result = composition(QInputMethodEvent(u"abc"_s, {}));
        QVERIFY(result.selection == CefRange(3, 3));
        QCOMPARE(result.underlines.size(), 1);
        QVERIFY(CefRange(result.underlines[0].range) == CefRange(0, 3));
    }

    void inputMethodReplacementRanges()
    {
        QInputMethodEvent event;
        event.setCommitString({}, -1, 1);
        const Composition input = composition(event);
        QCOMPARE(input.replacementStart, -1);
        QCOMPARE(input.replacementLength, 1);
        QVERIFY(inputMethodEdits(input, CefRange(2, 2))->replacement == CefRange(1, 2));
        QVERIFY(inputMethodEdits(input, CefRange(10, 10), CefRange(4, 7), true)->replacement
                == CefRange(3, 7));
        QVERIFY(!inputMethodEdits(input, CefRange::InvalidRange()));
        QVERIFY(!inputMethodEdits(input, CefRange(2, 2), CefRange::InvalidRange(), true));
        // An old composition callback must not replace the current caret after cancellation.
        QVERIFY(inputMethodEdits(input, CefRange(2, 2), CefRange(4, 7), false)->replacement
                == CefRange(1, 2));
        event.setCommitString(u"X"_s, -20, 20);
        QVERIFY(inputMethodEdits(composition(event), CefRange(2, 2))->replacement
                == CefRange(0, 2));
        const auto ordinary = inputMethodEdits(Composition(), CefRange::InvalidRange());
        QVERIFY(ordinary);
        QVERIFY(ordinary->replacement == CefRange::InvalidRange());
        QVERIFY(ordinary->removal == CefRange::InvalidRange());
        QVERIFY(ordinary->cursor == CefRange::InvalidRange());
    }

    void orderedInputMethodEdits_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QPoint>("selection");
        QTest::addColumn<QPoint>("preedit");
        QTest::addColumn<int>("start");
        QTest::addColumn<int>("length");
        QTest::addColumn<QString>("expected");
        QTest::addColumn<QPoint>("removal");
        QTest::addColumn<QPoint>("replacement");
        QTest::addColumn<int>("cursor");
        const QPoint none(-1, -1);
        QTest::newRow("reported selection") << u"abcd"_s << QPoint(1, 3) << none << -1 << 1
                                            << u"Xd"_s << none << QPoint(0, 3) << 1;
        QTest::newRow("reverse selection") << u"abcd"_s << QPoint(3, 1) << none << -1 << 1
                                           << u"Xd"_s << none << QPoint(0, 3) << 1;
        QTest::newRow("before selection") << u"abcdefghij"_s << QPoint(4, 6) << none << -3 << 1
                                          << u"aXcdghij"_s << QPoint(4, 6) << QPoint(1, 2) << 4;
        QTest::newRow("after selection") << u"abcdefghij"_s << QPoint(4, 6) << none << 2 << 1
                                         << u"abcdghXj"_s << QPoint(4, 6) << QPoint(6, 7) << 4;
        QTest::newRow("across selection") << u"abcdefghij"_s << QPoint(4, 6) << none << -1 << 2
                                          << u"abcXhij"_s << none << QPoint(3, 7) << 4;
        QTest::newRow("touch before") << u"abcdefghij"_s << QPoint(4, 6) << none << -1 << 1
                                      << u"abcXghij"_s << none << QPoint(3, 6) << 4;
        QTest::newRow("touch after") << u"abcdefghij"_s << QPoint(4, 6) << none << 0 << 1
                                     << u"abcdXhij"_s << none << QPoint(4, 7) << 5;
        QTest::newRow("caret") << u"abcdefghij"_s << QPoint(4, 4) << none << -1 << 1
                               << u"abcXefghij"_s << none << QPoint(3, 4) << 4;
        QTest::newRow("insertion before") << u"abcdefghij"_s << QPoint(4, 6) << none << -2 << 0
                                          << u"abXcdghij"_s << QPoint(4, 6) << QPoint(2, 2) << 5;
        QTest::newRow("insertion after") << u"abcdefghij"_s << QPoint(4, 6) << none << 2 << 0
                                         << u"abcdghXij"_s << QPoint(4, 6) << QPoint(6, 6) << 4;
        QTest::newRow("surrogate before") << u"a😀bc😀de"_s << QPoint(3, 5) << none << -2 << 2
                                          << u"aX😀de"_s << none << QPoint(1, 5) << 2;
        QTest::newRow("surrogate after") << u"a😀bc😀de"_s << QPoint(1, 3) << none << 2 << 2
                                         << u"abcXde"_s << QPoint(1, 3) << QPoint(3, 5) << 1;
        QTest::newRow("across preedit") << u"abにほんcd"_s << QPoint(4, 4) << QPoint(2, 5) << -1
                                        << 2 << u"aXd"_s << none << QPoint(1, 6) << 2;
        QTest::newRow("before preedit") << u"abcにdef"_s << QPoint(4, 4) << QPoint(3, 4) << -2 << 1
                                        << u"aXcdef"_s << QPoint(3, 4) << QPoint(1, 2) << 3;
        QTest::newRow("after preedit") << u"abcにdef"_s << QPoint(4, 4) << QPoint(3, 4) << 1 << 1
                                       << u"abcdXf"_s << QPoint(3, 4) << QPoint(4, 5) << 3;
    }

    void orderedInputMethodEdits()
    {
        QFETCH(QString, text);
        QFETCH(QPoint, selection);
        QFETCH(QPoint, preedit);
        QFETCH(int, start);
        QFETCH(int, length);
        QFETCH(QString, expected);
        QFETCH(QPoint, removal);
        QFETCH(QPoint, replacement);
        QFETCH(int, cursor);
        Composition input;
        input.commit = u"X"_s;
        input.preedit = u"p"_s;
        input.replacementStart = start;
        input.replacementLength = length;
        const auto edits =
                inputMethodEdits(input, CefRange(selection.x(), selection.y()),
                                 CefRange(preedit.x(), preedit.y()), preedit != QPoint(-1, -1));
        QVERIFY(edits);
        QVERIFY(edits->removal == CefRange(removal.x(), removal.y()));
        QVERIFY(edits->replacement == CefRange(replacement.x(), replacement.y()));
        QVERIFY(edits->cursor == CefRange(cursor, cursor));
        if (edits->removal != CefRange::InvalidRange())
            text.remove(edits->removal.from, edits->removal.to - edits->removal.from);
        text.replace(edits->replacement.from, edits->replacement.to - edits->replacement.from,
                     input.commit);
        QCOMPARE(text, expected);
    }

    void cursorShapes_data()
    {
        QTest::addColumn<int>("type");
        QTest::addColumn<Qt::CursorShape>("shape");

        QTest::newRow("pointer") << int(CT_POINTER) << Qt::ArrowCursor;
        QTest::newRow("hand") << int(CT_HAND) << Qt::PointingHandCursor;
        QTest::newRow("text") << int(CT_IBEAM) << Qt::IBeamCursor;
        QTest::newRow("wait") << int(CT_WAIT) << Qt::WaitCursor;
        QTest::newRow("progress") << int(CT_PROGRESS) << Qt::BusyCursor;
        QTest::newRow("n-resize") << int(CT_NORTHRESIZE) << Qt::SizeVerCursor;
        QTest::newRow("ew-resize") << int(CT_EASTWESTRESIZE) << Qt::SizeHorCursor;
        QTest::newRow("ne-resize") << int(CT_NORTHEASTRESIZE) << Qt::SizeBDiagCursor;
        QTest::newRow("nw-resize") << int(CT_NORTHWESTRESIZE) << Qt::SizeFDiagCursor;
        QTest::newRow("col-resize") << int(CT_COLUMNRESIZE) << Qt::SplitHCursor;
        QTest::newRow("move") << int(CT_MOVE) << Qt::SizeAllCursor;
        QTest::newRow("not-allowed") << int(CT_NOTALLOWED) << Qt::ForbiddenCursor;
        QTest::newRow("grab") << int(CT_GRAB) << Qt::OpenHandCursor;
        QTest::newRow("grabbing") << int(CT_GRABBING) << Qt::ClosedHandCursor;
        QTest::newRow("none") << int(CT_NONE) << Qt::BlankCursor;
        QTest::newRow("without a counterpart") << int(CT_ZOOMIN) << Qt::ArrowCursor;
    }

    void cursorShapes()
    {
        QFETCH(int, type);
        QTEST(cursorShape(cef_cursor_type_t(type)), "shape");
        QTEST(cursor(cef_cursor_type_t(type), CefCursorInfo()).shape(), "shape");
    }

    void customCursor()
    {
        QImage picture(8, 4, QImage::Format_ARGB32_Premultiplied);
        picture.fill(Qt::red);
        CefCursorInfo info;
        info.buffer = picture.bits();
        info.size = {8, 4};
        info.hotspot = {4, 2};
        info.image_scale_factor = 2;
        const QCursor result = cursor(CT_CUSTOM, info);
        QCOMPARE(result.shape(), Qt::BitmapCursor);
        QCOMPARE(result.hotSpot(), QPoint(2, 1));
        QCOMPARE(result.pixmap().size(), QSize(8, 4));
        QCOMPARE(result.pixmap().devicePixelRatio(), 2);
    }

    void customCursorWithoutPicture()
    {
        QCOMPARE(cursor(CT_CUSTOM, CefCursorInfo()).shape(), Qt::ArrowCursor);
    }

    void clicks()
    {
        ClickCounter counter(400ms, 5);
        QCOMPARE(counter.current(), 1);
        QCOMPARE(counter.press(Qt::LeftButton, {10, 10}, 1000ms), 1);
        QCOMPARE(counter.press(Qt::LeftButton, {12, 9}, 1200ms), 2);
        QCOMPARE(counter.press(Qt::LeftButton, {12, 9}, 1400ms), 3);
        QCOMPARE(counter.current(), 3);
        QCOMPARE(counter.press(Qt::LeftButton, {12, 9}, 1600ms), 1);
    }

    void separateClicks()
    {
        ClickCounter counter(400ms, 5);
        counter.press(Qt::LeftButton, {10, 10}, 1000ms);
        QCOMPARE(counter.press(Qt::LeftButton, {10, 10}, 1401ms), 1);
        QCOMPARE(counter.press(Qt::LeftButton, {16, 10}, 1500ms), 1);
        QCOMPARE(counter.press(Qt::RightButton, {16, 10}, 1600ms), 1);
    }
};

QTEST_MAIN(TestInputMapping)
#include "tst_inputmapping.moc"
