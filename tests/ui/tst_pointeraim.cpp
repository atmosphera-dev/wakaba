// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pointeraim.h"

#include "pointing.h"

#include <QSignalSpy>
#include <QTest>
#include <QThread>

#include <algorithm>
#include <optional>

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

    static bool heads(const QList<PointerStep> &steps, const QRectF &target,
                      std::chrono::milliseconds now)
    {
        return isHeadingFor(steps, target, now, pointing::widening);
    }

    // An element on the page, its source, and the line between them as Book draws it.
    static PointerPlaces book(const QRectF &element, const QRectF &source)
    {
        return {.element = element,
                .source = source,
                .gap = 9,
                .lineStart = {element.right() - 1, element.center().y()},
                .lineEnd = {source.left() + 1, source.center().y()},
                .styles = {}};
    }

    // Follows a way as PointerAim does, one step every 10 ms, and returns the first place
    // where the pointer means what is under it, or nothing. The first steps are left out:
    // nobody knows yet where they lead.
    static std::optional<QPointF> endOfWay(const QList<QPointF> &way, const PointerPlaces &places,
                                           PointerSide from)
    {
        QList<PointerStep> steps;
        for (int i = 0; i < way.size(); ++i) {
            steps.append({way[i], 1000ms + i * 10ms});
            const QList<PointerStep> last = steps.mid(std::max(0, i - 8));
            if (i > 2 && pointerWay(last, places, from, last.last().time) == PointerWay::None)
                return way[i];
        }
        return std::nullopt;
    }

    // From one place to another at this speed in pixels per second. Bent to the side by a
    // part of its length.
    static QList<QPointF> hand(QPointF from, QPointF to, double speed, double bend = 0)
    {
        const QLineF straight(from, to);
        const QPointF side = QPointF(-straight.dy(), straight.dx()) * bend;
        const int count = int(straight.length() / speed * 100);
        QList<QPointF> places;
        for (int i = 0; i <= count; ++i) {
            const double part = double(i) / count;
            places.append(from + (to - from) * part + side * 4 * part * (1 - part));
        }
        return places;
    }

private slots:
    void reset()
    {
        PointerAim aim;
        aim.setStyles(target);
        aim.moveOnPage({400, 260});
        aim.moveOnPage({420, 288});
        QVERIFY(aim.isAiming());
        QSignalSpy changed(&aim, &PointerAim::aimingChanged);
        aim.reset();
        QVERIFY(!aim.isAiming());
        QCOMPARE(changed.count(), 1);
        aim.reset();
        QCOMPARE(changed.count(), 1);
        // The old trajectory cannot continue into the next page.
        aim.moveOnPage({440, 316});
        QVERIFY(!aim.isAiming());
    }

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
        QTEST(heads(steps, target, steps.last().time), "heading");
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
            QVERIFY2(heads(last, target, last.last().time),
                     qPrintable(QDebug::toString(last.last().place)));
        }
    }

    void arrives()
    {
        for (const QPointF place :
             {target.topLeft(), QPointF(900, 735), QPointF(740, 800), QPointF(900, 800)}) {
            const QList<PointerStep> steps = way({700, 700}, place);
            QVERIFY2(heads(steps, target, steps.last().time), qPrintable(QDebug::toString(place)));
        }
    }

    void rests()
    {
        const QList<PointerStep> steps = way({400, 260}, {500, 400});
        QVERIFY(heads(steps, target, steps.last().time + pointing::restAfter - 1ms));
        QVERIFY(!heads(steps, target, steps.last().time + pointing::restAfter));
    }

    void turnsAway()
    {
        QList<PointerStep> steps = way({400, 260}, {500, 400});
        const auto start = steps.last().time;
        for (int i = 1; i <= 10; ++i)
            steps.append({QPointF(500, 400 - i * 10), start + i * 10ms});
        QVERIFY(!heads(steps, target, steps.last().time));
    }

    void startsFromRest()
    {
        const QList<PointerStep> steps{{{400, 260}, 1000ms}, {{404, 266}, 9000ms}};
        QVERIFY(heads(steps, target, 9000ms));
    }

    void shakingHand()
    {
        QList<PointerStep> steps = way({400, 260}, {500, 400});
        steps.append({QPointF(499, 401), steps.last().time + 10ms});
        QVERIFY(heads(steps, target, steps.last().time));
        // One pixel is no direction.
        QVERIFY(!heads({{{400, 260}, 1000ms}, {{401, 261}, 1010ms}}, target, 1010ms));
    }

    // The program was busy, and then hears of one small step at first.
    void smallStepAfterAPause()
    {
        QList<PointerStep> steps = way({400, 260}, {500, 400});
        steps.append({steps.last().place + QPointF(1, 1), steps.last().time + 110ms});
        QVERIFY(heads(steps, target, steps.last().time));
        // As slow as that, a pointer has a direction too.
        steps.clear();
        for (int i = 0; i < 20; ++i)
            steps.append({QPointF(400, 260) + i * QPointF(0.2, 0.3), 1000ms + i * 15ms});
        QVERIFY(heads(steps, target, steps.last().time));
    }

    void noTarget()
    {
        const QList<PointerStep> steps = way({400, 260}, {500, 400});
        QVERIFY(!heads(steps, QRectF(), steps.last().time));
        QVERIFY(!heads({}, target, 0ms));
    }

    void aimEndsWithRest()
    {
        PointerAim aim;
        aim.setStyles(target);
        QSignalSpy changed(&aim, &PointerAim::aimingChanged);
        aim.moveOnPage({400, 260});
        QVERIFY(!aim.isAiming());
        aim.moveOnPage({420, 288});
        QVERIFY(aim.isAiming());
        QTRY_VERIFY(!aim.isAiming());
        QCOMPARE(changed.count(), 2);
        // The same place again is not a movement.
        aim.moveOnPage({420, 288});
        QVERIFY(!aim.isAiming());
    }

    void changedPlacesEndTheWayImmediately()
    {
        PointerAim aim;
        aim.setStyles(target);
        aim.moveOnPage({400, 260});
        aim.moveOnPage({420, 288});
        QVERIFY(aim.isAiming());
        aim.setStyles({});
        QVERIFY(!aim.isAiming());
    }

    void targetsOnTheOtherSides()
    {
        // The page element, seen from the source, and lines far above the pointer.
        const QRectF left(40, 300, 200, 60);
        QVERIFY(heads(way({900, 330}, {800, 330}), left, 1100ms));
        QVERIFY(!heads(way({800, 330}, {900, 330}), left, 1100ms));
        QVERIFY(!heads(way({900, 330}, {900, 230}), left, 1100ms));
        const QRectF above(700, 60, 500, 30);
        QVERIFY(heads(way({100, 700}, {200, 600}), above, 1100ms));
        QVERIFY(!heads(way({100, 700}, {200, 700}), above, 1100ms));
    }

    void lineAsDrawn()
    {
        const QPointF start(100, 50);
        const QPointF end(500, 450);
        QCOMPARE(pointOnLine(start, end, 0), start);
        QCOMPARE(pointOnLine(start, end, 0.5), QPointF(300, 250));
        QCOMPARE(pointOnLine(start, end, 1), end);
        // It sets out level.
        QVERIFY(pointOnLine(start, end, 0.1).y() < 70);
    }

    void corridor()
    {
        const PointerPlaces places = book({40, 100, 200, 40}, {700, 400, 500, 200});
        const double narrow = pointing::corridorAtElement;
        QVERIFY(isInCorridor(places.lineStart + QPointF(0, narrow - 1), places));
        QVERIFY(!isInCorridor(places.lineStart + QPointF(0, narrow + 5), places));
        QVERIFY(!isInCorridor(places.lineStart - QPointF(0, narrow + 5), places));
        // All the lines, and not much more.
        QVERIFY(isInCorridor({701, 400}, places));
        QVERIFY(isInCorridor({701, 600}, places));
        QVERIFY(!isInCorridor({701, 385}, places));
        QVERIFY(!isInCorridor({701, 615}, places));
        // Halfway it is half as much wider.
        const QPointF middle = pointOnLine(places.lineStart, places.lineEnd, 0.5);
        QVERIFY(isInCorridor(middle, places));
        QVERIFY(!isInCorridor(middle + QPointF(0, 200), places));
        // Many lines close to the element don't make it reach back over the page.
        const PointerPlaces close = book({40, 300, 600, 60}, {700, 100, 500, 400});
        QVERIFY(isInCorridor({690, 130}, close));
        QVERIFY(isInCorridor({690, 470}, close));
        QVERIFY(!isInCorridor({600, 250}, close));
        QVERIFY(!isInCorridor({600, 410}, close));
        // It moves with the line.
        const PointerPlaces moved = book({40, 500, 200, 40}, {700, 400, 500, 200});
        QVERIFY(!isInCorridor(places.lineStart, moved));
        // Without an outline there is none.
        QVERIFY(!isInCorridor(middle, book({}, {700, 400, 500, 200})));
    }

    void across_data()
    {
        QTest::addColumn<QRectF>("element");
        QTest::addColumn<QRectF>("source");
        QTest::addColumn<double>("speed");
        QTest::addColumn<double>("bend");

        const QRectF heading(40, 300, 500, 60);
        const QRectF level(700, 310, 600, 32);
        const QRectF above(700, 60, 600, 32);
        const QRectF below(700, 760, 600, 32);
        const QRectF many(700, 200, 600, 400);
        QTest::newRow("straight") << heading << level << 1000. << 0.;
        QTest::newRow("slow") << heading << level << 100. << 0.;
        QTest::newRow("bent up") << heading << level << 700. << -0.08;
        QTest::newRow("bent down") << heading << level << 700. << 0.08;
        QTest::newRow("far above") << heading << above << 700. << 0.;
        QTest::newRow("far above, slow") << heading << above << 100. << 0.;
        QTest::newRow("far above, bent") << heading << above << 700. << 0.1;
        QTest::newRow("far below") << heading << below << 700. << 0.;
        QTest::newRow("far below, bent") << heading << below << 700. << -0.1;
        QTest::newRow("many lines") << heading << many << 700. << 0.;
        QTest::newRow("from a small one") << QRectF(100, 700, 60, 20) << above << 700. << 0.;
        QTest::newRow("from a tall one") << QRectF(40, 60, 500, 800) << level << 700. << 0.;
    }
    void across()
    {
        QFETCH(QRectF, element);
        QFETCH(QRectF, source);
        QFETCH(double, speed);
        QFETCH(double, bend);
        const PointerPlaces places = book(element, source);
        // From several places on the element to several on its lines, and back.
        for (const double down : {0.2, 0.5, 0.8}) {
            const QPointF onPage =
                    element.topLeft() + QPointF(element.width() * 0.3, element.height() * down);
            for (const double right : {0.05, 0.4}) {
                const QPointF onSource =
                        source.topLeft() + QPointF(source.width() * right, source.height() * 0.5);
                const auto there =
                        endOfWay(hand(onPage, onSource, speed, bend), places, PointerSide::Page);
                QVERIFY2(!there, qPrintable(QDebug::toString(there.value_or(QPointF()))));
                const auto back =
                        endOfWay(hand(onSource, onPage, speed, -bend), places, PointerSide::Source);
                QVERIFY2(!back, qPrintable(QDebug::toString(back.value_or(QPointF()))));
                // Back at once, without a rest in the source: until it is on the element.
                const auto atOnce =
                        endOfWay(hand(onSource, onPage, speed, -bend), places, PointerSide::Page);
                QVERIFY2(!atOnce || element.contains(*atOnce),
                         qPrintable(QDebug::toString(atOnce.value_or(QPointF()))));
            }
        }
    }

    void leavingOnPurpose()
    {
        const PointerPlaces places = book({40, 300, 500, 60}, {700, 310, 600, 32});
        const auto leaves = [&](const QList<QPointF> &way) {
            return endOfWay(way, places, PointerSide::Page).has_value();
        };
        // Down the page from the element, or out of the corridor on the way.
        QVERIFY(leaves(hand({300, 340}, {300, 500}, 500)));
        QVERIFY(leaves(hand({580, 330}, {580, 500}, 500)));
        QVERIFY(leaves(hand({580, 330}, {500, 600}, 500)));
        // To other lines of the source.
        QVERIFY(leaves(hand({690, 330}, {900, 600}, 500)));
        // Along the element, away from the source.
        QVERIFY(leaves(hand({500, 330}, {100, 330}, 500)));
    }

    // Inside the element, the source and what is between them, for the side it comes from.
    void waysAndRests()
    {
        const PointerPlaces places = book({40, 300, 500, 60}, {700, 200, 600, 300});
        const auto still = [](QPointF place) {
            return QList<PointerStep>{{place - QPointF(0, 1), 900ms}, {place, 1000ms}};
        };
        const auto wayAt = [&](QPointF place, PointerSide from) {
            return pointerWay(still(place), places, from, 1000ms);
        };
        QCOMPARE(wayAt({620, 330}, PointerSide::Page), PointerWay::Corridor);
        QCOMPARE(wayAt({620, 330}, PointerSide::Source), PointerWay::Corridor);
        // Where it arrives, it hasn't chosen anything yet; where it starts, it has.
        QCOMPARE(wayAt({900, 330}, PointerSide::Page), PointerWay::Corridor);
        QCOMPARE(wayAt({900, 330}, PointerSide::Source), PointerWay::None);
        QCOMPARE(wayAt({300, 330}, PointerSide::Source), PointerWay::Corridor);
        QCOMPARE(wayAt({300, 330}, PointerSide::Page), PointerWay::None);

        // Between the element and its outline.
        QCOMPARE(wayAt({300, 303}, PointerSide::Page), PointerWay::Corridor);

        const QList<PointerStep> steps = still({620, 330});
        const auto way = [&](std::chrono::milliseconds rested) {
            return pointerWay(steps, places, PointerSide::Page, 1000ms + rested);
        };
        QCOMPARE(way(pointing::corridorRest - 1ms), PointerWay::Corridor);
        QCOMPARE(way(pointing::corridorRest), PointerWay::None);
        QCOMPARE(restOn(PointerWay::Corridor), pointing::corridorRest);
        QCOMPARE(restOn(PointerWay::Heading), pointing::restAfter);
    }

    // After a rest in the source, the pointer starts from there.
    void restingEndsTheWay()
    {
        PointerAim aim;
        const PointerPlaces places = book({40, 300, 500, 60}, {700, 200, 600, 300});
        aim.setElement(places.element);
        aim.setSource(places.source);
        aim.setLineStart(places.lineStart);
        aim.setLineEnd(places.lineEnd);
        QList<bool> rested;
        connect(&aim, &PointerAim::aimingChanged, this, [&] {
            // Long enough to mean what is there, without waiting again.
            rested << (aim.rested() >= pointing::settleAfter.count());
        });

        aim.moveOnPage({300, 330});
        QVERIFY(!aim.isAiming());
        aim.moveOnPage({580, 330});
        QVERIFY(aim.isAiming());
        aim.moveOnSource({720, 330});
        aim.moveOnSource({730, 400});
        QVERIFY(aim.isAiming());
        QTRY_VERIFY(!aim.isAiming());
        QCOMPARE(rested, QList<bool>({false, true}));
        QCOMPARE(aim.rested(), 0);
        // From now on, moving down these lines is pointing at them.
        aim.moveOnSource({730, 420});
        QVERIFY(!aim.isAiming());
        // And the way back holds.
        aim.moveOnSource({660, 330});
        QVERIFY(aim.isAiming());
        aim.moveOnPage({500, 330});
        QVERIFY(aim.isAiming());
        // Turning away ends it as well, but not by resting.
        aim.moveOnPage({500, 700});
        QVERIFY(!aim.isAiming());
        QCOMPARE(rested.last(), false);
    }

    // From the element, or from its lines, down to the number.
    static PointerPlaces bookWithStyles()
    {
        PointerPlaces places = book({40, 100, 500, 60}, {740, 160, 700, 30});
        places.styles = {740, 735, 700, 165};
        return places;
    }

    void partOfTheWay()
    {
        const PointerPlaces places = bookWithStyles();
        const auto page = PointerSide::Page;
        const auto source = PointerSide::Source;
        QCOMPARE(partOfWayToStyles({300, 130}, places, page), 0);
        QCOMPARE(partOfWayToStyles({800, 170}, places, source), 0);
        QCOMPARE(partOfWayToStyles({800, 800}, places, page), 1);
        QCOMPARE(partOfWayToStyles({800, (190 + 735) / 2.}, places, source), 0.5);
        QVERIFY(partOfWayToStyles({640, 450}, places, page) > pointing::partToStyles);
        QVERIFY(partOfWayToStyles({400, 220}, places, page) < pointing::partToStyles);
        // Close to the lines, but it didn't come from there.
        QVERIFY(partOfWayToStyles({760, 300}, places, page) > pointing::partToStyles);
        QVERIFY(partOfWayToStyles({760, 300}, places, source) < pointing::partToStyles);
        QCOMPARE(partOfWayToStyles({640, 450}, {}, page), 0);
    }

    // A stop on the way to the CSS part doesn't mean what is there. Close to where it began,
    // it does.
    void stopOnTheWayToTheStyles_data()
    {
        QTest::addColumn<QPointF>("from");
        QTest::addColumn<QPointF>("to");
        QTest::addColumn<PointerSide>("side");
        QTest::addColumn<bool>("holds");
        QTest::newRow("halfway on the page")
                << QPointF(300, 130) << QPointF(560, 440) << PointerSide::Page << true;
        QTest::newRow("halfway on the lines")
                << QPointF(800, 175) << QPointF(810, 460) << PointerSide::Source << true;
        QTest::newRow("just below")
                << QPointF(300, 130) << QPointF(400, 250) << PointerSide::Page << false;
        QTest::newRow("some lines down")
                << QPointF(800, 175) << QPointF(805, 290) << PointerSide::Source << false;
        QTest::newRow("elsewhere")
                << QPointF(300, 130) << QPointF(250, 600) << PointerSide::Page << false;
    }
    void stopOnTheWayToTheStyles()
    {
        QFETCH(QPointF, from);
        QFETCH(QPointF, to);
        QFETCH(PointerSide, side);
        QFETCH(bool, holds);
        const QList<PointerStep> steps = way(from, to);
        const auto after = [&](std::chrono::milliseconds rest) {
            return pointerWay(steps, bookWithStyles(), side, steps.last().time + rest)
                    != PointerWay::None;
        };
        QCOMPARE(after(500ms), holds);
        QCOMPARE(after(1200ms), holds);
        QVERIFY(!after(pointing::stylesRest));
    }

    // The hand shakes while it rests, and then goes on or turns away.
    void shakingOnTheWayToTheStyles()
    {
        PointerAim aim;
        const PointerPlaces places = bookWithStyles();
        aim.setElement(places.element);
        aim.setSource(places.source);
        aim.setLineStart(places.lineStart);
        aim.setLineEnd(places.lineEnd);
        aim.setStyles(places.styles);
        const auto go = [&](QPointF from, QPointF to) {
            for (int i = 0; i <= 10; ++i) {
                aim.moveOnPage(from + (to - from) * i / 10);
                QTest::qWait(10);
            }
        };
        go({300, 130}, {560, 440});
        QVERIFY(aim.isAiming());
        for (int i = 1; i <= 6; ++i) {
            QTest::qWait(100);
            aim.moveOnPage(QPointF(560 - i % 2 * 2, 440 - i % 3));
            QVERIFY(aim.isAiming());
        }
        go({560, 440}, {620, 510});
        QVERIFY(aim.isAiming());
        go({620, 510}, {400, 510});
        QVERIFY(!aim.isAiming());
        // Not for ever.
        go({300, 130}, {560, 440});
        QVERIFY(aim.isAiming());
        QTRY_VERIFY(!aim.isAiming());
    }

    void geometryKeepsTheLastMovementDeadline()
    {
        for (const auto way : {PointerWay::Heading, PointerWay::Corridor}) {
            const auto deadline = 1000ms + restOn(way) - pointing::catchUp;
            QCOMPARE(remainingRest(way, 1000ms, 1000ms), deadline - 1000ms);
            QCOMPARE(remainingRest(way, 1000ms, deadline - 1ms), 1ms);
            QCOMPARE(remainingRest(way, 1000ms, deadline), 0ms);
            QCOMPARE(remainingRest(way, 1000ms, deadline + 100ms), 0ms);
        }
    }

    void settling()
    {
        SettlingNode node;
        QSignalSpy settled(&node, &SettlingNode::settled);
        // Crossing lines: only the last one counts.
        node.offer(1);
        node.offer(2);
        node.offer(3);
        node.offer(3);
        QCOMPARE(settled.count(), 0);
        QTRY_COMPARE(settled.count(), 1);
        QCOMPARE(settled[0][0].toInt(), 3);
        // The keyboard doesn't wait, and what the mouse was on before is over.
        node.offer(4);
        node.choose(5);
        QCOMPARE(settled.count(), 2);
        QCOMPARE(settled[1][0].toInt(), 5);
        node.offer(6);
        node.cancel();
        QTest::qWait(3 * pointing::settleAfter.count());
        QCOMPARE(settled.count(), 2);
    }

    // What the pointer has rested already counts, but only a whole rest is enough.
    void settlingAfterARest()
    {
        SettlingNode node;
        QSignalSpy settled(&node, &SettlingNode::settled);
        node.offer(1, node.time() - 1);
        QCOMPARE(settled.count(), 0);
        QTRY_COMPARE(settled.count(), 1);
        node.offer(2, node.time());
        QCOMPARE(settled.count(), 2);
        QCOMPARE(settled[1][0].toInt(), 2);
        // And nothing else follows.
        QTest::qWait(3 * pointing::settleAfter.count());
        QCOMPARE(settled.count(), 2);
    }

    // A pointer that only stops on its way hasn't rested for long enough to mean something.
    void stoppingOnTheWay()
    {
        PointerAim aim;
        aim.setStyles(target);
        QList<int> rested;
        connect(&aim, &PointerAim::aimingChanged, this, [&] { rested << aim.rested(); });
        aim.moveOnPage({400, 260});
        QTest::qWait(5);
        aim.moveOnPage({420, 288});
        QVERIFY(aim.isAiming());
        QTRY_VERIFY(!aim.isAiming());
        QCOMPARE(rested.size(), 2);
        QCOMPARE(rested.first(), 0);
        QVERIFY(rested.last() > 0);
    }

    // The program was busy, and the next movement is already waiting.
    void busyIsNoRest_data()
    {
        QTest::addColumn<std::chrono::milliseconds>("busy");
        // Some of them end just after the pointer would have rested.
        for (const int part : {60, 80, 101, 110, 130, 200, 400}) {
            QTest::addRow("%d%% of the time of a rest", part)
                    << std::chrono::milliseconds(pointing::restAfter * part / 100);
        }
    }
    void busyIsNoRest()
    {
        QFETCH(std::chrono::milliseconds, busy);
        PointerAim aim;
        aim.setStyles(target);
        aim.moveOnPage({400, 260});
        QSignalSpy changed(&aim, &PointerAim::aimingChanged);
        // Twice in a row, as with a large window that is slow to draw.
        for (int step = 1; step <= 3; ++step) {
            aim.moveOnPage(QPointF(400, 260) + step * QPointF(20, 28));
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
