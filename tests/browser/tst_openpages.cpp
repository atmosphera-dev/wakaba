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
    void lateCreationObeysTheOwnersAlreadyCommittedClosing()
    {
        int requests = 0;
        OpenPages pages([&](const auto &) { ++requests; });
        pages.creating();
        pages.closeNow();
        QCOMPARE(requests, 0);
        QVERIFY(pages.isClosingNow());
        // The injected closer needs no real browser process for this lifecycle check.
        pages.created(nullptr);
        QCOMPARE(requests, 1);
        QVERIFY(!pages.isEmpty());
        QVERIFY(pages.isClosingNow());
    }

    void closingRequestsEveryPageAlreadyTracked()
    {
        int requests = 0;
        OpenPages pages([&](const auto &) { ++requests; });
        pages.creating();
        pages.created(nullptr);
        pages.creating();
        pages.created(nullptr);
        QCOMPARE(requests, 0);
        pages.closeNow();
        QCOMPARE(requests, 2);
        QVERIFY(pages.isClosingNow());
    }

    void lastCancelledCreationNotifiesWaiters()
    {
        OpenPages pages;
        QSignalSpy closed(&pages, &OpenPages::allClosed);
        pages.creating();
        QVERIFY(!pages.isEmpty());
        pages.notCreated();
        QVERIFY(pages.isEmpty());
        QCOMPARE(closed.size(), 1);
    }

    void anotherPendingCreationKeepsWaitersPending()
    {
        OpenPages pages;
        QSignalSpy closed(&pages, &OpenPages::allClosed);
        pages.creating();
        pages.creating();
        pages.notCreated();
        QVERIFY(!pages.isEmpty());
        QCOMPARE(closed.size(), 0);
        pages.notCreated();
        QCOMPARE(closed.size(), 1);
    }

    void cancelledCreationFinishesForcedClosing()
    {
        OpenPages pages;
        QSignalSpy closed(&pages, &OpenPages::allClosed);
        pages.creating();
        pages.closeNow();
        QVERIFY(pages.isClosingNow());
        pages.notCreated();
        QVERIFY(!pages.isClosingNow());
        QCOMPARE(closed.size(), 1);
    }
};

QTEST_GUILESS_MAIN(TestOpenPages)
#include "tst_openpages.moc"
