// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "rowheights.h"

#include <QRandomGenerator>
#include <QTest>

using namespace wakaba;

class TestRowHeights : public QObject
{
    Q_OBJECT

private slots:
    void nothing()
    {
        RowHeights rows;
        QCOMPARE(rows.count(), 0);
        QCOMPARE(rows.total(), 0);
        QCOMPARE(rows.rowAt(5), -1);
        rows.insert(0, {3, 4});
        rows.remove(0, 2);
        QCOMPARE(rows.rowAt(0), -1);
        QCOMPARE(rows.top(0), 0);
    }

    void places()
    {
        RowHeights rows;
        rows.reset({10, 20, 5});
        QCOMPARE(rows.top(0), 0);
        QCOMPARE(rows.top(1), 10);
        QCOMPARE(rows.top(2), 30);
        QCOMPARE(rows.top(3), 35);
        QCOMPARE(rows.total(), 35);
        // A row starts at its upper edge. What is outside belongs to the closest one.
        QCOMPARE(rows.rowAt(-4), 0);
        QCOMPARE(rows.rowAt(9.9), 0);
        QCOMPARE(rows.rowAt(10), 1);
        QCOMPARE(rows.rowAt(34.9), 2);
        QCOMPARE(rows.rowAt(400), 2);
    }

    void fractionalTopsBelongToTheirRows()
    {
        RowHeights rows;
        rows.reset(QList<double>(1000, 31.71));
        for (int row = 0; row < rows.count(); ++row) {
            QCOMPARE(rows.rowAt(rows.top(row)), row);
            if (row > 0)
                QCOMPARE(rows.rowAt(rows.top(row) - 0.001), row - 1);
        }
    }

    // The same changes on a plain list give the same places.
    void changes()
    {
        QRandomGenerator random(7);
        RowHeights rows;
        QList<double> plain;
        const auto somewhere = [&](qsizetype size) { return int(random.bounded(int(size) + 1)); };
        for (int step = 0; step < 400; ++step) {
            const int kind = random.bounded(3);
            if (kind == 0 || plain.size() < 3) {
                QList<double> added;
                for (int i = random.bounded(1, 6); i > 0; --i)
                    added.append(random.bounded(1, 90) / 2.0);
                const int row = somewhere(plain.size());
                rows.insert(row, added);
                for (int i = 0; i < added.size(); ++i)
                    plain.insert(row + i, added.at(i));
            } else if (kind == 1) {
                const int row = random.bounded(int(plain.size()));
                const int count = random.bounded(1, 1 + int(qMin(4, plain.size() - row)));
                rows.remove(row, count);
                plain.remove(row, count);
            } else {
                const int row = random.bounded(int(plain.size()));
                plain[row] = random.bounded(1, 90) / 2.0;
                rows.set(row, plain.at(row));
            }
            QCOMPARE(rows.count(), plain.size());
            double top = 0;
            for (int row = 0; row < plain.size(); ++row) {
                QCOMPARE(rows.height(row), plain.at(row));
                QCOMPARE(rows.top(row), top);
                QCOMPARE(rows.rowAt(top), row);
                top += plain.at(row);
                QCOMPARE(rows.rowAt(top - 0.25), row);
            }
            QCOMPARE(rows.total(), top);
        }
    }
};

QTEST_APPLESS_MAIN(TestRowHeights)
#include "tst_rowheights.moc"
