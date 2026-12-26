// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pointeraim.h"

#include <QSignalSpy>
#include <QTest>
#include <QThread>

#include <algorithm>

using namespace wakaba;
using namespace std::chrono_literals;

class TestPointerAim : public QObject
{
    Q_OBJECT

private:
    // As the CSS part lies in the window: at the right, at the bottom.
    const QRectF target{740, 735, 700, 165};

    // One step every 10 ms from one place to another.
    static QList<PointerStep> way(QPointF from, QPointF to, int steps = 10)
    {
        QList<PointerStep> places;
        for (int i = 0; i <= steps; ++i)
            places.append({from + (to - from) * i / steps, 1000ms + i * 10ms});
        return places;
    }

private slots:
    void directions_data()
    {
        QTest::addColumn<QPointF>("from");
        QTest::addColumn<QPointF>("to");
        QTest::addColumn<bool>("heading");

        const QPointF onPage(400, 260);
        QTest::newRow("to the number") << onPage << QPointF(500, 400) << true;
        QTest::newRow("to the upper corner") << onPage << QPointF(468, 355) << true;
        QTest::newRow("a bit above") << onPage << QPointF(472, 350) << true;
        QTest::newRow("to the lower corner") << onPage << QPointF(434, 324) << true;
        QTest::newRow("down the page") << onPage << QPointF(400, 330) << false;
        QTest::newRow("to the source") << onPage << QPointF(500, 260) << false;
        QTest::newRow("up") << onPage << QPointF(420, 160) << false;
        QTest::newRow("back") << onPage << QPointF(300, 120) << false;

        // Beside the target, and below its upper edge.
        QTest::newRow("beside, right") << QPointF(400, 800) << QPointF(450, 800) << true;
        QTest::newRow("beside, left") << QPointF(400, 800) << QPointF(350, 800) << false;

        const QPointF inSource(900, 400);
        QTest::newRow("down the source") << inSource << QPointF(900, 450) << true;
        QTest::newRow("down and right") << inSource << QPointF(940, 450) << true;
        QTest::newRow("up the source") << inSource << QPointF(900, 350) << false;
        QTest::newRow("along a line") << inSource << QPointF(1000, 400) << false;
    }
    void directions()
    {
        QFETCH(QPointF, from);
        QFETCH(QPointF, to);
        const QList<PointerStep> steps = way(from, to);
        QTEST(isHeadingFor(steps, target, steps.last().time), "heading");
    }

    // From a heading to the number of its size: nothing on the way may take over.
    void wholeWay_data()
    {
        QTest::addColumn<QRectF>("target");
        QTest::addColumn<QPointF>("from");
        QTest::addColumn<QPointF>("to");
        QTest::newRow("usual window")
                << QRectF(739, 678, 701, 222) << QPointF(460, 265) << QPointF(896, 757);
        QTest::newRow("from far left")
                << QRectF(739, 678, 701, 222) << QPointF(60, 265) << QPointF(896, 757);
        QTest::newRow("from the right")
                << QRectF(739, 678, 701, 222) << QPointF(700, 265) << QPointF(896, 757);
        QTest::newRow("to undo") << QRectF(739, 678, 701, 222) << QPointF(460, 265)
                                 << QPointF(1050, 757);
        QTest::newRow("small window")
                << QRectF(617, 478, 583, 222) << QPointF(101, 261) << QPointF(775, 557);
    }
    void wholeWay()
    {
        QFETCH(QRectF, target);
        QFETCH(QPointF, from);
        QFETCH(QPointF, to);
        const QList<PointerStep> steps = way(from, to, 60);
        for (int i = 1; i < steps.size(); ++i) {
            const QList<PointerStep> last = steps.mid(std::max(0, i - 8), std::min(i, 8) + 1);
            QVERIFY2(isHeadingFor(last, target, last.last().time),
                     qPrintable(QDebug::toString(last.last().place)));
        }
    }

    void arrives()
    {
        for (const QPointF place : {target.topLeft(), QPointF(900, 735), QPointF(740, 800),
                                    QPointF(900, 800)}) {
            const QList<PointerStep> steps = way({700, 700}, place);
            QVERIFY2(isHeadingFor(steps, target, steps.last().time),
                     qPrintable(QDebug::toString(place)));
        }
    }

    void rests()
    {
        const QList<PointerStep> steps = way({400, 260}, {500, 400});
        QVERIFY(isHeadingFor(steps, target, steps.last().time + aim::restAfter - 1ms));
        QVERIFY(!isHeadingFor(steps, target, steps.last().time + aim::restAfter));
    }

    void turnsAway()
    {
        QList<PointerStep> steps = way({400, 260}, {500, 400});
        const auto start = steps.last().time;
        for (int i = 1; i <= 10; ++i)
            steps.append({QPointF(500, 400 - i * 10), start + i * 10ms});
        QVERIFY(!isHeadingFor(steps, target, steps.last().time));
    }

    void startsFromRest()
    {
        const QList<PointerStep> steps{{{400, 260}, 1000ms}, {{404, 266}, 9000ms}};
        QVERIFY(isHeadingFor(steps, target, 9000ms));
    }

    void shakingHand()
    {
        QList<PointerStep> steps = way({400, 260}, {500, 400});
        steps.append({QPointF(499, 401), steps.last().time + 10ms});
        QVERIFY(isHeadingFor(steps, target, steps.last().time));
        // One pixel is no direction.
        QVERIFY(!isHeadingFor({{{400, 260}, 1000ms}, {{401, 261}, 1010ms}}, target, 1010ms));
    }

    void noTarget()
    {
        const QList<PointerStep> steps = way({400, 260}, {500, 400});
        QVERIFY(!isHeadingFor(steps, QRectF(), steps.last().time));
        QVERIFY(!isHeadingFor({}, target, 0ms));
    }

    void aimEndsWithRest()
    {
        PointerAim aim;
        aim.setProperty("target", target);
        QSignalSpy changed(&aim, &PointerAim::aimingChanged);
        aim.moveTo({400, 260});
        QVERIFY(!aim.isAiming());
        aim.moveTo({420, 288});
        QVERIFY(aim.isAiming());
        QTRY_VERIFY(!aim.isAiming());
        QCOMPARE(changed.count(), 2);
        // The same place again is not a movement.
        aim.moveTo({420, 288});
        QVERIFY(!aim.isAiming());
    }

    // The program was busy, and the next movement is already waiting.
    void busyIsNoRest_data()
    {
        QTest::addColumn<std::chrono::milliseconds>("busy");
        // Some of them end just after the pointer would have rested.
        for (const int part : {60, 80, 101, 110, 130, 200, 400}) {
            QTest::addRow("%d%% of the time of a rest", part)
                    << std::chrono::milliseconds(aim::restAfter * part / 100);
        }
    }
    void busyIsNoRest()
    {
        QFETCH(std::chrono::milliseconds, busy);
        PointerAim aim;
        aim.setProperty("target", target);
        aim.moveTo({400, 260});
        QSignalSpy changed(&aim, &PointerAim::aimingChanged);
        // Twice in a row, as with a large window that is slow to draw.
        for (int step = 1; step <= 3; ++step) {
            aim.moveTo(QPointF(400, 260) + step * QPointF(20, 28));
            QThread::sleep(busy);
            // The movement comes a bit later than the timers.
            QTest::qWait(5);
            QVERIFY(aim.isAiming());
        }
        QCOMPARE(changed.count(), 1);
        QTRY_VERIFY(!aim.isAiming());
    }
};

QTEST_GUILESS_MAIN(TestPointerAim)
#include "tst_pointeraim.moc"
