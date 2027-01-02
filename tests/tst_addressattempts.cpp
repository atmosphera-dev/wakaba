// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "addressattempts.h"

#include <QTest>

#include <variant>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestAddressAttempts : public QObject
{
    Q_OBJECT

private slots:
    void attempts_data()
    {
        QTest::addColumn<QString>("typed");
        QTest::addColumn<QString>("first");
        QTest::addColumn<QString>("otherwise");

        QTest::newRow("name with a dot")
                << u"wikipedia.org"_s << u"https://wikipedia.org"_s << u"http://wikipedia.org"_s;
        QTest::newRow("path, query and place")
                << u"a.org/b?c#d"_s << u"https://a.org/b?c#d"_s << u"http://a.org/b?c#d"_s;
        QTest::newRow("port") << u"a.org:8080"_s << u"https://a.org:8080"_s
                              << u"http://a.org:8080"_s;
        QTest::newRow("digits in the name")
                << u"3sat.de"_s << u"https://3sat.de"_s << u"http://3sat.de"_s;
        QTest::newRow("other letters")
                << u"b\u00fccher.example"_s << u"https://b\u00fccher.example"_s
                << u"http://b\u00fccher.example"_s;

        QTest::newRow("one part") << u"router"_s << u"http://router"_s << u"https://router"_s;
        QTest::newRow("IPv4") << u"192.168.0.1"_s << u"http://192.168.0.1"_s
                              << u"https://192.168.0.1"_s;
        QTest::newRow("short IPv4") << u"127.1"_s << u"http://127.1"_s << u"https://127.1"_s;
        QTest::newRow("IPv6") << u"[::1]:8000/a"_s << u"http://[::1]:8000/a"_s
                              << u"https://[::1]:8000/a"_s;
        QTest::newRow("localhost")
                << u"LocalHost:3000"_s << u"http://localhost:3000"_s << u"https://localhost:3000"_s;
        QTest::newRow("name in localhost")
                << u"shop.localhost"_s << u"http://shop.localhost"_s << u"https://shop.localhost"_s;

        QTest::newRow("port of http")
                << u"a.org:80"_s << u"http://a.org:80"_s << u"https://a.org:80"_s;
        QTest::newRow("port of https")
                << u"router:443"_s << u"https://router:443"_s << u"http://router:443"_s;

        QTest::newRow("http typed") << u"http://a.org"_s << u"http://a.org"_s << QString();
        QTest::newRow("https typed") << u"https://router"_s << u"https://router"_s << QString();
    }
    void attempts()
    {
        QFETCH(QString, typed);
        QFETCH(QString, first);
        QFETCH(QString, otherwise);
        const AddressResult address = parseAddress(typed);
        QVERIFY(std::holds_alternative<Address>(address));
        const AddressAttempts attempts = addressesToTry(std::get<Address>(address));
        QCOMPARE(attempts.first, QUrl(first));
        QCOMPARE(attempts.otherwise, QUrl(otherwise));
    }

    // With the switch for them. Nothing else is different then.
    void homeDomains_data()
    {
        QTest::addColumn<QString>("typed");
        QTest::addColumn<QString>("only");
        QTest::newRow("name") << u"search.home"_s << u"http://search.home"_s;
        QTest::newRow("capitals") << u"Search.HOME/a?b#c"_s << u"http://search.home/a?b#c"_s;
        QTest::newRow("longer name") << u"a.b.home"_s << u"http://a.b.home"_s;
        QTest::newRow("port") << u"nas.home:5000"_s << u"http://nas.home:5000"_s;
        QTest::newRow("port of http") << u"nas.home:80"_s << u"http://nas.home:80"_s;
        for (const char *same :
             {"nas.home:443", "https://nas.home", "http://nas.home", "home.example", "nothome",
              "home", "nothome.example", "a.nothome", "nas.homes", "router", "192.168.0.1",
              "localhost", "wikipedia.org"})
            QTest::newRow(same) << QString::fromLatin1(same) << QString();
    }
    void homeDomains()
    {
        QFETCH(QString, typed);
        QFETCH(QString, only);
        const AddressAttempts usual = addressesToTry(std::get<Address>(parseAddress(typed)));
        QCOMPARE(withHomeDomains(usual),
                 only.isEmpty() ? usual : AddressAttempts{.first = QUrl(only)});
    }
};

QTEST_GUILESS_MAIN(TestAddressAttempts)
#include "tst_addressattempts.moc"
