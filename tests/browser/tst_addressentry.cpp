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
    void open_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QUrl>("address");

        QTest::newRow("name") << u"wikipedia.org"_s << QUrl(u"https://wikipedia.org"_s);
        QTest::newRow("at home") << u"printer"_s << QUrl(u"http://printer"_s);
        QTest::newRow("whole address")
                << u"https://wikipedia.org/a?b#c"_s << QUrl(u"https://wikipedia.org/a?b#c"_s);
        QTest::newRow("question") << u"how do volcanoes work"_s << QUrl();
        QTest::newRow("nothing") << QString() << QUrl();
        QTest::newRow("page of the engine") << u"chrome://version"_s << QUrl();
        QTest::newRow("file") << u"file:///etc/passwd"_s << QUrl();
        QTest::newRow("script") << u"javascript:alert(1)"_s << QUrl();
    }
    void open()
    {
        QFETCH(QString, text);
        QFETCH(QUrl, address);
        PageView view;
        QCOMPARE(AddressEntry().open(text, false, &view), !address.isEmpty());
        QCOMPARE(view.address(), address);
    }

    void homeDomains()
    {
        PageView view;
        QVERIFY(AddressEntry().open(u"nas.home"_s, false, &view));
        QCOMPARE(view.address(), QUrl(u"https://nas.home"_s));
        QVERIFY(AddressEntry().open(u"nas.home"_s, true, &view));
        QCOMPARE(view.address(), QUrl(u"http://nas.home"_s));
        QVERIFY(AddressEntry().open(u"https://nas.home"_s, true, &view));
        QCOMPARE(view.address(), QUrl(u"https://nas.home"_s));
        // From another program.
        const AddressAttempts asked = *webAddress(u"search.home"_s);
        AddressEntry().openAttempts(asked.first, asked.otherwise, true, &view);
        QCOMPARE(view.address(), QUrl(u"http://search.home"_s));
        AddressEntry().openAttempts(asked.first, asked.otherwise, false, &view);
        QCOMPARE(view.address(), QUrl(u"https://search.home"_s));
    }
};

QTEST_MAIN(TestAddressEntry)
#include "tst_addressentry.moc"
