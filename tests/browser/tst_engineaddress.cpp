// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "engineaddress.h"

#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestEngineAddress : public QObject
{
    Q_OBJECT

private slots:
    void engineForm_data()
    {
        QTest::addColumn<QString>("address");
        QTest::addColumn<QByteArray>("written");

        QTest::newRow("no path") << u"https://site.example"_s << "https://site.example/"_ba;
        QTest::newRow("no path, a question")
                << u"https://site.example?b"_s << "https://site.example/?b"_ba;
        QTest::newRow("no path, a place")
                << u"https://site.example#c"_s << "https://site.example/#c"_ba;
        QTest::newRow("capitals") << u"HTTPS://Site.EXAMPLE/A"_s << "https://site.example/A"_ba;
        QTest::newRow("usual port of https")
                << u"https://site.example:443/a"_s << "https://site.example/a"_ba;
        QTest::newRow("usual port of http")
                << u"http://site.example:80"_s << "http://site.example/"_ba;
        QTest::newRow("port of the other scheme")
                << u"https://site.example:80/"_s << "https://site.example:80/"_ba;
        QTest::newRow("other port")
                << u"http://site.example:8080"_s << "http://site.example:8080/"_ba;
        QTest::newRow("name that isn't ASCII")
                << u"https://M\u00fcnchen.example"_s << "https://xn--mnchen-3ya.example/"_ba;
        QTest::newRow("path that isn't ASCII")
                << u"https://site.example/\u00e4"_s << "https://site.example/%C3%A4"_ba;
        QTest::newRow("dots") << u"https://site.example/a/../b"_s << "https://site.example/b"_ba;
        QTest::newRow("short IP address") << u"http://127.1"_s << "http://127.0.0.1/"_ba;
        QTest::newRow("already so")
                << u"https://site.example/a?b#c"_s << "https://site.example/a?b#c"_ba;
        QTest::newRow("no site") << u"about:blank"_s << "about:blank"_ba;
        QTest::newRow("Wakaba's") << u"wakaba:not-an-address"_s << "wakaba:not-an-address"_ba;
        QTest::newRow("nothing") << QString() << QByteArray();
    }
    void engineForm()
    {
        QFETCH(QString, address);
        QFETCH(QByteArray, written);
        const QUrl result = engineAddress(QUrl(address));
        QCOMPARE(result.toEncoded(), written);
        // What the engine says stays as it is.
        QCOMPARE(engineAddress(QUrl::fromEncoded(written)).toEncoded(), written);
        QVERIFY(isSameDocument(QUrl(address), QUrl::fromEncoded(written)));
        QVERIFY(isSameDocument(QUrl::fromEncoded(written), QUrl(address)));
    }

    // Web content can lead there: the engine takes such a name.
    void nameThatQtRefuses()
    {
        const auto told = [](const char *address) { return QUrl::fromEncoded(address); };
        const QUrl address = told("https://a!b.com/a");
        QVERIFY(!address.isValid() && !address.isEmpty() && address.toEncoded().isEmpty());
        QCOMPARE(engineAddress(address), address);
        QVERIFY(isSameDocument(address, told("https://a!b.com/a#c")));
        QVERIFY(!isSameDocument(address, told("https://a!b.com/b")));
        QVERIFY(!isSameDocument(address, told("http://a!b.com/a")));
        for (const QUrl &ours : {QUrl(u"https://b.com/a"_s), QUrl(u"wakaba:a"_s), QUrl()}) {
            QVERIFY(!isSameDocument(address, ours));
            QVERIFY(!isSameDocument(ours, address));
        }
    }

    void sameDocument_data()
    {
        QTest::addColumn<QUrl>("other");
        QTest::addColumn<bool>("same");

        QTest::newRow("place in it") << QUrl(u"https://site.example/a?b#d"_s) << true;
        QTest::newRow("scheme") << QUrl(u"http://site.example/a?b"_s) << false;
        QTest::newRow("name") << QUrl(u"https://www.site.example/a?b"_s) << false;
        QTest::newRow("port") << QUrl(u"https://site.example:80/a?b"_s) << false;
        QTest::newRow("path") << QUrl(u"https://site.example/a/?b"_s) << false;
        QTest::newRow("capitals in the path") << QUrl(u"https://site.example/A?b"_s) << false;
        QTest::newRow("question") << QUrl(u"https://site.example/a"_s) << false;
        QTest::newRow("nothing") << QUrl() << false;
    }
    void sameDocument()
    {
        QFETCH(QUrl, other);
        QFETCH(bool, same);
        QCOMPARE(isSameDocument(QUrl(u"https://site.example/a?b#c"_s), other), same);
        QCOMPARE(isSameDocument(other, QUrl(u"https://site.example/a?b#c"_s)), same);
    }
};

QTEST_GUILESS_MAIN(TestEngineAddress)
#include "tst_engineaddress.moc"
