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
        const auto address = startAddress({});
        QVERIFY(address);
        QCOMPARE(*address, AddressAttempts());
    }

    void addresses()
    {
        const QUrl site(u"https://wikipedia.org"_s);
        QCOMPARE(startAddress({u"wikipedia.org"_s}),
                 AddressAttempts(site, QUrl(u"http://wikipedia.org"_s)));
        QCOMPARE(startAddress({u"https://wikipedia.org"_s}), AddressAttempts(site));
    }

    void refused_data()
    {
        QTest::addColumn<QStringList>("arguments");

        QTest::newRow("not an address") << QStringList{u"how do volcanoes work"_s};
        QTest::newRow("engine switch") << QStringList{u"--no-sandbox"_s};
        QTest::newRow("internal page") << QStringList{u"chrome://version"_s};
        QTest::newRow("file on a host") << QStringList{u"file://localhost/etc/passwd"_s};
        QTest::newRow("two") << QStringList{u"a.org"_s, u"b.org"_s};
    }

    void refused()
    {
        QFETCH(QStringList, arguments);
        QVERIFY(!startAddress(arguments));
    }
};

QTEST_GUILESS_MAIN(TestStartAddress)
#include "tst_startaddress.moc"
