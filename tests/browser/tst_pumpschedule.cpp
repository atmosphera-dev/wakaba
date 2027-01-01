// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pumpschedule.h"

#include <QTest>

using namespace wakaba;
using namespace std::chrono_literals;

class TestPumpSchedule : public QObject
{
    Q_OBJECT

private:
    const PumpSchedule::TimePoint start{1h};

private slots:
    void nothingIsDueAtFirst()
    {
        const PumpSchedule schedule;
        QVERIFY(!schedule.due());
    }

    void requests_data()
    {
        QTest::addColumn<QList<int>>("delays");
        QTest::addColumn<int>("due");

        QTest::newRow("now") << QList{0} << 0;
        QTest::newRow("later") << QList{20} << 20;
        QTest::newRow("too late") << QList{500} << 33;
        QTest::newRow("in the past") << QList{-5} << 0;
        QTest::newRow("earlier one wins") << QList{20, 5} << 5;
        QTest::newRow("later one doesn't replace") << QList{5, 20} << 5;
    }

    void requests()
    {
        QFETCH(QList<int>, delays);
        PumpSchedule schedule;
        for (const int delay : delays)
            schedule.request(start, std::chrono::milliseconds(delay));
        QVERIFY(schedule.due());
        QTEST(int((*schedule.due() - start) / 1ms), "due");
    }

    void hugeDelay()
    {
        PumpSchedule schedule;
        schedule.request(start, std::chrono::milliseconds::max());
        QCOMPARE(*schedule.due() - start, PumpSchedule::maxWait);
    }

    void runsAgainWithoutRequest()
    {
        PumpSchedule schedule;
        QVERIFY(schedule.begin(start));
        QVERIFY(!schedule.due());
        schedule.end(start + 1ms);
        QCOMPARE(*schedule.due(), start + 1ms + PumpSchedule::maxWait);
    }

    void requestDuringRunCounts()
    {
        PumpSchedule schedule;
        QVERIFY(schedule.begin(start));
        schedule.request(start + 1ms, 4ms);
        QVERIFY(!schedule.due());
        schedule.end(start + 2ms);
        QCOMPARE(*schedule.due(), start + 5ms);
    }

    void requestBeforeRunIsDone()
    {
        PumpSchedule schedule;
        schedule.request(start, 0ms);
        QVERIFY(schedule.begin(start));
        schedule.end(start);
        QCOMPARE(*schedule.due(), start + PumpSchedule::maxWait);
    }

    void fullRunIsContinuedAtOnce()
    {
        PumpSchedule schedule;
        QVERIFY(schedule.begin(start));
        schedule.end(start + PumpSchedule::fullRun);
        QCOMPARE(*schedule.due(), start + PumpSchedule::fullRun);
    }

    void noRunInsideRun()
    {
        PumpSchedule schedule;
        QVERIFY(schedule.begin(start));
        QVERIFY(!schedule.begin(start + 1ms));
        schedule.end(start + 2ms);
        QVERIFY(schedule.begin(start + 3ms));
    }
};

QTEST_GUILESS_MAIN(TestPumpSchedule)
#include "tst_pumpschedule.moc"
