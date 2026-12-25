// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "coordinates.h"

#include <QTest>

using namespace wakaba;

class TestCoordinates : public QObject
{
    Q_OBJECT

private slots:
    // Measured with Alloy 0.1.0 on a page of cells of 40 x 50 CSS pixels: the cell under a
    // real mouse. The same for screen scale 1 and 2.
    void documentPoint_data()
    {
        QTest::addColumn<QPointF>("mouse");
        QTest::addColumn<double>("zoom");
        QTest::addColumn<QPointF>("scroll");
        QTest::addColumn<QPoint>("cell");

        const QPointF top(0, 0);
        const QPointF scrolled(120, 1000);
        QTest::newRow("plain 1") << QPointF(210, 130) << 1.0 << top << QPoint(5, 2);
        QTest::newRow("plain 2") << QPointF(330, 310) << 1.0 << top << QPoint(8, 6);
        QTest::newRow("plain 3") << QPointF(90, 350) << 1.0 << top << QPoint(2, 7);
        QTest::newRow("scrolled 1") << QPointF(210, 130) << 1.0 << scrolled << QPoint(8, 22);
        QTest::newRow("scrolled 2") << QPointF(330, 310) << 1.0 << scrolled << QPoint(11, 26);
        QTest::newRow("scrolled 3") << QPointF(90, 350) << 1.0 << scrolled << QPoint(5, 27);
        QTest::newRow("zoomed 1") << QPointF(210, 130) << 1.5 << top << QPoint(3, 1);
        QTest::newRow("zoomed 2") << QPointF(330, 310) << 1.5 << top << QPoint(5, 4);
        QTest::newRow("zoomed 3") << QPointF(90, 350) << 1.5 << top << QPoint(1, 4);
        QTest::newRow("both 1") << QPointF(210, 130) << 1.5 << scrolled << QPoint(6, 21);
        QTest::newRow("both 2") << QPointF(330, 310) << 1.5 << scrolled << QPoint(8, 24);
        QTest::newRow("both 3") << QPointF(90, 350) << 1.5 << scrolled << QPoint(4, 24);
    }

    void documentPoint()
    {
        QFETCH(QPointF, mouse);
        QFETCH(double, zoom);
        QFETCH(QPointF, scroll);
        QFETCH(QPoint, cell);
        const QPoint point = wakaba::documentPoint(mouse, zoom, scroll);
        QCOMPARE(QPoint(point.x() / 40, point.y() / 50), cell);
    }

    void pointsAreRoundedDown()
    {
        QCOMPARE(wakaba::documentPoint({9.9, 9.9}, 1, {0, 0}), QPoint(9, 9));
        QCOMPARE(wakaba::documentPoint({10, 10}, 3, {0.5, 0}), QPoint(3, 3));
        QCOMPARE(wakaba::documentPoint({-0.5, 0}, 1, {0, 0}), QPoint(-1, 0));
    }

    // From the same measurement: DevTools said 120,150 to 160,200 with both scroll positions.
    void viewRect()
    {
        const QRectF box = boundsOfQuad({120, 150, 160, 150, 160, 200, 120, 200});
        QCOMPARE(box, QRectF(120, 150, 40, 50));
        QCOMPARE(wakaba::viewRect(box, 1), QRectF(120, 150, 40, 50));
        QCOMPARE(wakaba::viewRect(box, 1.5), QRectF(180, 225, 60, 75));
    }

    void quads()
    {
        // Turned by 45 degrees.
        QCOMPARE(boundsOfQuad({10, 0, 20, 10, 10, 20, 0, 10}), QRectF(0, 0, 20, 20));
        QCOMPARE(boundsOfQuad({}), QRectF());
        QCOMPARE(boundsOfQuad({1, 2, 3}), QRectF());
    }
};

QTEST_GUILESS_MAIN(TestCoordinates)
#include "tst_coordinates.moc"
