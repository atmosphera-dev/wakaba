// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "idtext.h"

#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestIdText : public QObject
{
    Q_OBJECT

private slots:
    void survivesBothWays()
    {
        const QUuid id(u"aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee"_s);
        QCOMPARE(idToText(id), u"aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee"_s);
        QVERIFY(idFromText(idToText(id)) == id);
    }

    void refusesOtherTexts_data()
    {
        QTest::addColumn<QString>("text");
        QTest::newRow("empty") << QString();
        QTest::newRow("word") << u"school"_s;
        QTest::newRow("null id") << u"00000000-0000-0000-0000-000000000000"_s;
        QTest::newRow("braces") << u"{aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee}"_s;
        QTest::newRow("capitals") << u"AAAAAAAA-bbbb-4ccc-8ddd-eeeeeeeeeeee"_s;
        QTest::newRow("something after it") << u"aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee/.."_s;
    }

    void refusesOtherTexts()
    {
        QFETCH(QString, text);
        QVERIFY(!idFromText(text));
    }
};

QTEST_GUILESS_MAIN(TestIdText)
#include "tst_idtext.moc"
