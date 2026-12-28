// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "openpages.h"

#include <QSignalSpy>
#include <QTest>

using namespace wakaba;

class TestOpenPages : public QObject
{
    Q_OBJECT

private slots:
    void cancelledCreation()
    {
        OpenPages pages;
        QSignalSpy closed(&pages, &OpenPages::allClosed);
        pages.creating();
        QVERIFY(!pages.isEmpty());
        pages.notCreated();
        QVERIFY(pages.isEmpty());
        QCOMPARE(closed.count(), 1);
    }

    void onlyTheLastCancellationCloses()
    {
        OpenPages pages;
        QSignalSpy closed(&pages, &OpenPages::allClosed);
        pages.creating();
        pages.creating();
        pages.closeNow();
        QVERIFY(pages.isClosingNow());
        pages.notCreated();
        QVERIFY(!pages.isEmpty());
        QCOMPARE(closed.count(), 0);
        pages.notCreated();
        QVERIFY(pages.isEmpty());
        QVERIFY(!pages.isClosingNow());
        QCOMPARE(closed.count(), 1);
    }

    void queuedCancellation()
    {
        OpenPages pages;
        QSignalSpy closed(&pages, &OpenPages::allClosed);
        pages.creating();
        pages.closeNow();
        QMetaObject::invokeMethod(&pages, &OpenPages::notCreated, Qt::QueuedConnection);
        QVERIFY(!pages.isEmpty());
        QTRY_COMPARE(closed.count(), 1);
        QVERIFY(pages.isEmpty());
        QVERIFY(!pages.isClosingNow());
    }
};

QTEST_GUILESS_MAIN(TestOpenPages)

#include "tst_openpages.moc"
