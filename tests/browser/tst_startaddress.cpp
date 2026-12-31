// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "startaddress.h"

#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestStartAddress : public QObject
{
    Q_OBJECT

private slots:
    void noArguments()
    {
        QVERIFY(startAddress({}).isEmpty());
        QVERIFY(startAddress({QString()}).isEmpty());
        QCOMPARE(startAddress({}), StartAddress());
    }

    void addresses()
    {
        const QUrl site(u"https://wikipedia.org"_s);
        QCOMPARE(startAddress({u"wikipedia.org"_s}).address,
                 AddressAttempts(site, QUrl(u"http://wikipedia.org"_s)));
        QCOMPARE(startAddress({u"https://wikipedia.org"_s}).address, AddressAttempts(site));
        QVERIFY(startAddress({u"https://wikipedia.org"_s}).notAnAddress.isEmpty());
        QVERIFY(!startAddress({u"https://wikipedia.org"_s}).isEmpty());
    }

    // They are shown on the page that says so, and nothing is done with them.
    void notAnAddress_data()
    {
        QTest::addColumn<QStringList>("arguments");
        QTest::addColumn<QString>("shown");

        const auto same = [](const char *row, const QString &text) {
            QTest::newRow(row) << QStringList{text} << text;
        };
        same("words", u"how do volcanoes work"_s);
        same("engine switch", u"--no-sandbox"_s);
        same("internal page", u"chrome://version"_s);
        same("page in a file", u"/home/kid/my page.html"_s);
        same("the same as an address", u"file:///home/kid/page.html"_s);
        same("mail", u"mailto:kid@example.org"_s);
        QTest::newRow("two") << QStringList{u"a.org"_s, u"b.org"_s} << u"a.org b.org"_s;
        QTest::newRow("more than one line") << QStringList{u"a\nb\tc"_s} << u"a b c"_s;
        // What is left of it when it is shortened would be one.
        const QString address = u"https://example.org/"_s + QString(3000, u'a');
        QTest::newRow("begins like an address") << QStringList{address + u" b"_s} << address.first(2000);
        QTest::newRow("endless") << QStringList{QString(100000, u' ') + QString(100000, u'?')}
                                 << QString(2000, u'?');
    }

    void notAnAddress()
    {
        QFETCH(QStringList, arguments);
        const StartAddress start = startAddress(arguments);
        QVERIFY(start.address.first.isEmpty());
        QTEST(start.notAnAddress, "shown");
        QVERIFY(!start.isEmpty());
        // Handed to another program it is still the same.
        const StartRequest request = startRequest(arguments);
        QVERIFY(request.notAnAddress);
        QCOMPARE(startAddressOf(request), start);
        // However it is marked there.
        const StartRequest endless{.text = QString(5000, u'?'), .notAnAddress = true};
        QCOMPARE(startAddressOf(endless).notAnAddress.size(), 2000);
    }
};

QTEST_GUILESS_MAIN(TestStartAddress)
#include "tst_startaddress.moc"
