// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "addressentry.h"

#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestAddressEntry : public QObject
{
    Q_OBJECT

private slots:
    void read_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QUrl>("address");

        QTest::newRow("name") << u"wikipedia.org"_s << QUrl(u"http://wikipedia.org"_s);
        QTest::newRow("whole address")
                << u"https://wikipedia.org/a?b#c"_s << QUrl(u"https://wikipedia.org/a?b#c"_s);
        QTest::newRow("question") << u"how do volcanoes work"_s << QUrl();
        QTest::newRow("nothing") << QString() << QUrl();
        QTest::newRow("page of the engine") << u"chrome://version"_s << QUrl();
        QTest::newRow("file") << u"file:///etc/passwd"_s << QUrl();
        QTest::newRow("script") << u"javascript:alert(1)"_s << QUrl();
    }
    void read()
    {
        QFETCH(QString, text);
        QTEST(AddressEntry().read(text), "address");
        QCOMPARE(webAddress(text).has_value(), !AddressEntry().read(text).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestAddressEntry)
#include "tst_addressentry.moc"
