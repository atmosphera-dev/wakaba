// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "wheelsteps.h"

#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSignalSpy>
#include <QTest>
#include <QWheelEvent>

#include <cmath>
#include <memory>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestWheelSteps : public QObject
{
    Q_OBJECT

private:
    QQmlEngine m_engine;
    std::unique_ptr<QQuickItem> m_list;
    std::unique_ptr<WheelSteps> m_wheel;

    // Returns whether somebody took the event.
    bool turn(QPoint angle, QPoint pixels = {}, Qt::ScrollPhase phase = Qt::NoScrollPhase)
    {
        QWheelEvent event({5, 5}, {5, 5}, pixels, angle, Qt::NoButton, Qt::NoModifier, phase,
                          false);
        event.setAccepted(false);
        QCoreApplication::sendEvent(m_list.get(), &event);
        return event.isAccepted();
    }
    double y() const { return m_list->property("contentY").toDouble(); }
    double x() const { return m_list->property("contentX").toDouble(); }

private slots:
    void init()
    {
        QQmlComponent component(&m_engine);
        component.setData("import QtQuick\nFlickable { width: 100; height: 100;"
                          " contentWidth: 1000; contentHeight: 1000; topMargin: 14;"
                          " bottomMargin: 16; contentY: 200 }",
                          {});
        m_list.reset(qobject_cast<QQuickItem *>(component.create()));
        QVERIFY(m_list);
        m_wheel = std::make_unique<WheelSteps>();
        m_wheel->setTarget(m_list.get());
    }

    void distances()
    {
        QCOMPARE(wheelDistance(-120), 48);
        QCOMPARE(wheelDistance(240), -96);
        QCOMPARE(wheelDistance(-15), 6);
        QVERIFY(isWholeSteps(120));
        QVERIFY(isWholeSteps(-360));
        QVERIFY(!isWholeSteps(-15));
        QVERIFY(!isWholeSteps(0));
        QVERIFY(isAcross({-20, 10}));
        QVERIFY(!isAcross({10, -20}));
        QVERIFY(!isAcross({0, 0}));
    }

    // The same way for each step, however they follow each other.
    void steps_data()
    {
        QTest::addColumn<int>("pause");
        QTest::newRow("all at once") << 0;
        QTest::newRow("one into the other") << 40;
        QTest::newRow("one by one") << 200;
    }

    void steps()
    {
        QFETCH(int, pause);
        QSignalSpy used(m_wheel.get(), &WheelSteps::used);
        connect(m_list.get(), SIGNAL(contentYChanged()), this, SLOT(note()));
        m_places.clear();
        for (int i = 0; i < 6; ++i) {
            QVERIFY(turn({0, -120}));
            QTest::qWait(pause);
        }
        QTRY_VERIFY(!m_wheel->isMoving());
        QCOMPARE(y(), 200 + 6 * 48);
        QCOMPARE(used.count(), 6);
        // Always onwards, and on whole pixels.
        for (int i = 0; i < m_places.size(); ++i) {
            QCOMPARE(m_places.at(i), std::round(m_places.at(i)));
            QVERIFY(m_places.at(i) >= (i == 0 ? 200 : m_places.at(i - 1)));
        }
    }

    void turningBackCountsFromHere()
    {
        for (int i = 0; i < 5; ++i)
            turn({0, -120});
        QTRY_VERIFY(y() > 210);
        const double here = y();
        turn({0, 120});
        QTRY_VERIFY(!m_wheel->isMoving());
        QCOMPARE(y(), here - 48);
    }

    void reversesBeforeTheFirstFrame()
    {
        QVERIFY(turn({0, -120}));
        QVERIFY(turn({0, 120}));
        QTRY_VERIFY(!m_wheel->isMoving());
        QCOMPARE(y(), 152);
    }

    void smallMovementsAtOnce()
    {
        QVERIFY(turn({0, -15}));
        QCOMPARE(y(), 206);
        QVERIFY(!m_wheel->isMoving());
        QVERIFY(turn({0, 30}));
        QCOMPARE(y(), 194);
        // Less than a pixel each.
        for (int i = 0; i < 30; ++i)
            turn({0, -1});
        QCOMPARE(y(), 206);
        // Someone else's place counts, not what was left before.
        m_list->setProperty("contentY", 300);
        turn({0, -15});
        QCOMPARE(y(), 306);
    }

    void ends()
    {
        for (int i = 0; i < 10; ++i)
            turn({0, 120});
        QTRY_VERIFY(!m_wheel->isMoving());
        QCOMPARE(y(), -14);
        // Something around it may move now.
        QVERIFY(!turn({0, 120}));
        for (int i = 0; i < 40; ++i)
            turn({0, -120});
        QTRY_VERIFY(!m_wheel->isMoving());
        QCOMPARE(y(), 1000 + 16 - 100);
        QVERIFY(!turn({0, -120}));
    }

    void othersWin()
    {
        turn({0, -120});
        QVERIFY(m_wheel->isMoving());
        m_list->setProperty("contentY", 700);
        QVERIFY(!m_wheel->isMoving());
        QTest::qWait(wheel::stepDuration * 2);
        QCOMPARE(y(), 700);
    }

    // The start of the content can move while the wheel scrolls; see RowView.
    void changesAboveDontMatter()
    {
        turn({0, -120});
        m_list->setProperty("topMargin", 500);
        QVERIFY(m_wheel->isMoving());
        QTRY_VERIFY(!m_wheel->isMoving());
        QCOMPARE(y(), 248);
    }

    void touchpadsAreForOthers()
    {
        turn({}, {}, Qt::ScrollBegin);
        turn({0, -120}, {0, -10}, Qt::ScrollUpdate);
        QVERIFY(!m_wheel->isMoving());
        turn({}, {}, Qt::ScrollEnd);
    }

    void sideways()
    {
        m_wheel->setProperty("sideways", true);
        turn({0, -120});
        QTRY_VERIFY(!m_wheel->isMoving());
        QCOMPARE(x(), 48);
        turn({-120, 0});
        QTRY_VERIFY(!m_wheel->isMoving());
        QCOMPARE(x(), 96);
        QCOMPARE(y(), 200);
        // Fingers in either direction, four times as far as they move.
        turn({}, {}, Qt::ScrollBegin);
        QVERIFY(turn({0, -36}, {0, -3}, Qt::ScrollUpdate));
        QCOMPARE(x(), 108);
        QVERIFY(turn({24, 12}, {2, 1}, Qt::ScrollUpdate));
        QCOMPARE(x(), 100);
        QCOMPARE(y(), 200);
    }

    void notWhileItCantScroll()
    {
        m_list->setProperty("interactive", false);
        turn({0, -120});
        QVERIFY(!m_wheel->isMoving());
        QCOMPARE(y(), 200);
    }

    void withoutATarget()
    {
        turn({0, -120});
        m_list.reset();
        QTest::qWait(wheel::stepDuration * 2);
        QVERIFY(!m_wheel->target());
    }

public slots:
    void note() { m_places.append(y()); }

private:
    QList<double> m_places;
};

QTEST_MAIN(TestWheelSteps)
#include "tst_wheelsteps.moc"
