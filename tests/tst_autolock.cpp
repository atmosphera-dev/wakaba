// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "autolock.h"

#include <QSet>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

class TestAutoLock : public QObject
{
    Q_OBJECT

private slots:
    void defaults()
    {
        const AutoLock autoLock;
        QCOMPARE(autoLock.time, AutoLockTime::FifteenMinutes);
        QVERIFY(autoLock.withComputer);
    }

    void choices()
    {
        const QList<std::chrono::milliseconds> lengths{1min,  2min, 5min, 10min, 15min,
                                                       30min, 1h,   2h,   4h,    8h};
        const QStringList texts{u"1m"_s, u"2m"_s, u"5m"_s, u"10m"_s, u"15m"_s,  u"30m"_s,
                                u"1h"_s, u"2h"_s, u"4h"_s, u"8h"_s,  u"never"_s};
        const QList<AutoLockTime> times = autoLockTimes();
        QCOMPARE(times.size(), texts.size());
        for (int i = 0; i < times.size(); ++i) {
            QCOMPARE(autoLockTimeToText(times.at(i)), texts.at(i));
            QCOMPARE(autoLockTimeFromText(texts.at(i)), times.at(i));
            if (i < lengths.size())
                QVERIFY(toMilliseconds(times.at(i)) == lengths.at(i));
        }
        QCOMPARE(times.last(), AutoLockTime::Never);
        QVERIFY(!toMilliseconds(AutoLockTime::Never));
        QCOMPARE(toMilliseconds(AutoLockTime::EightHours)->count(), 28'800'000);
    }

    void minutes()
    {
        QList<int> all;
        for (const AutoLockTime time : autoLockTimes()) {
            all << toMinutes(time);
            QVERIFY(autoLockTimeFromMinutes(all.last()) == time);
        }
        QCOMPARE(all, QList<int>({1, 2, 5, 10, 15, 30, 60, 120, 240, 480, 0}));
        QVERIFY(!autoLockTimeFromMinutes(3));
        QVERIFY(!autoLockTimeFromMinutes(-1));
    }

    void unknownTimeGivesTheDefault_data()
    {
        QTest::addColumn<QString>("text");
        QTest::newRow("empty") << QString();
        QTest::newRow("another number") << u"3m"_s;
        QTest::newRow("no unit") << u"5"_s;
        QTest::newRow("zero") << u"0m"_s;
        QTest::newRow("negative") << u"-5m"_s;
        QTest::newRow("capitals") << u"NEVER"_s;
        QTest::newRow("space") << u" 5m"_s;
    }

    void unknownTimeGivesTheDefault()
    {
        QFETCH(QString, text);
        QCOMPARE(autoLockTimeFromText(text), AutoLockTime::FifteenMinutes);
    }

    void withComputer()
    {
        QCOMPARE(withComputerToText(true), u"on"_s);
        QCOMPARE(withComputerToText(false), u"off"_s);
        QVERIFY(withComputerFromText(u"on"_s));
        QVERIFY(!withComputerFromText(u"off"_s));
        for (const QString &unknown : {QString(), u"OFF"_s, u"false"_s, u"0"_s})
            QVERIFY(withComputerFromText(unknown));
    }
};

QTEST_GUILESS_MAIN(TestAutoLock)
#include "tst_autolock.moc"
