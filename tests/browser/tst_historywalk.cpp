// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "historywalk.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestHistoryWalk : public QObject
{
    Q_OBJECT

private:
    // What the walk sends, and the answers to that. Its pages have the ids 100, 101 and so on.
    struct Setup
    {
        QList<QJsonObject> sent;
        HistoryWalk walk{
                [this](const QByteArray &json) { sent << QJsonDocument::fromJson(json).object(); }};

        static QByteArray answer(int id, const QByteArray &result = "{}")
        {
            return "{\"id\":" + QByteArray::number(id) + ",\"result\":" + result + '}';
        }
        bool tellHistory(const QJsonObject &question, int current, int count)
        {
            QJsonArray entries;
            for (int i = 0; i < count; ++i)
                entries.append(
                        QJsonObject{{u"id"_s, 100 + i}, {u"url"_s, u"https://a.example/"_s}});
            const QJsonObject result{{u"currentIndex"_s, current}, {u"entries"_s, entries}};
            return walk.receive(answer(question.value("id"_L1).toInt(),
                                       QJsonDocument(result).toJson(QJsonDocument::Compact)));
        }
    };

private slots:
    void goesBack()
    {
        Setup s;
        s.walk.back(2);
        QCOMPARE(s.sent.size(), 1);
        QCOMPARE(s.sent.first().value("method"_L1), u"Page.getNavigationHistory"_s);
        QVERIFY(s.tellHistory(s.sent.first(), 3, 5));
        // Not from inside of the answer: Alloy ends the program for that.
        QCOMPARE(s.sent.size(), 1);
        QCoreApplication::processEvents();
        QCOMPARE(s.sent.size(), 2);
        QCOMPARE(s.sent.last().value("method"_L1), u"Page.navigateToHistoryEntry"_s);
        QCOMPARE(s.sent.last().value("params"_L1), QJsonObject({{u"entryId"_s, 101}}));
        QVERIFY(s.sent.last().value("id"_L1) != s.sent.first().value("id"_L1));
        // The answer to that is for nobody else either.
        QVERIFY(s.walk.receive(Setup::answer(s.sent.last().value("id"_L1).toInt())));
        QCOMPARE(s.sent.size(), 2);
    }

    void staysWhereThereIsNothing()
    {
        Setup s;
        s.walk.back(0);
        QVERIFY(s.sent.isEmpty());
        s.walk.back(2);
        QVERIFY(s.tellHistory(s.sent.first(), 1, 2));
        QCoreApplication::processEvents();
        QCOMPARE(s.sent.size(), 1);
        s.walk.back(2);
        QVERIFY(s.walk.receive("{\"id\":" + QByteArray::number(s.sent.last().value("id"_L1).toInt())
                               + ",\"error\":{\"message\":\"no\"}}"));
        QCoreApplication::processEvents();
        QCOMPARE(s.sent.size(), 2);
    }

    void onlyTheNewestCounts()
    {
        Setup s;
        s.walk.back(1);
        s.walk.cancel();
        QVERIFY(s.tellHistory(s.sent.first(), 3, 5));
        QCoreApplication::processEvents();
        QCOMPARE(s.sent.size(), 1);
        // Also when the answer is there already.
        s.walk.back(1);
        QVERIFY(s.tellHistory(s.sent.at(1), 3, 5));
        s.walk.cancel();
        QCoreApplication::processEvents();
        QCOMPARE(s.sent.size(), 2);
        s.walk.back(1);
        s.walk.back(3);
        QVERIFY(s.tellHistory(s.sent.at(2), 3, 5));
        QCoreApplication::processEvents();
        QCOMPARE(s.sent.size(), 4);
        QVERIFY(s.tellHistory(s.sent.at(3), 3, 5));
        QCoreApplication::processEvents();
        QCOMPARE(s.sent.last().value("params"_L1), QJsonObject({{u"entryId"_s, 100}}));
    }

    void leavesOtherMessages()
    {
        Setup s;
        s.walk.back(1);
        for (const QByteArray &other :
             {Setup::answer(1), Setup::answer(1900000000), Setup::answer(2000000001),
              "{\"method\":\"Page.frameNavigated\",\"params\":{}}"_ba, "{}"_ba, ""_ba})
            QVERIFY(!s.walk.receive(other));
        QCOMPARE(s.sent.size(), 1);
    }
};

QTEST_GUILESS_MAIN(TestHistoryWalk)
#include "tst_historywalk.moc"
