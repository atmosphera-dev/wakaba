// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "addressinput.h"

#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestAddressInput : public QObject
{
    Q_OBJECT

private slots:
    void addresses_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QByteArray>("url");
        QTest::addColumn<bool>("schemeWasTyped");

        const auto untyped = [](const char *name, const QString &text, const QByteArray &url) {
            QTest::newRow(name) << text << url << false;
        };
        const auto typed = [](const char *name, const QString &text, const QByteArray &url) {
            QTest::newRow(name) << text << url << true;
        };

        untyped("one label", u"wikipedia"_s, "http://wikipedia");
        untyped("two labels", u"search.home"_s, "http://search.home");
        untyped("localhost", u"localhost"_s, "http://localhost");
        untyped("port and path", u"localhost:8080/x"_s, "http://localhost:8080/x");
        untyped("path, query, fragment", u"en.wikipedia.org/wiki/Volcano?a=b#c"_s,
                "http://en.wikipedia.org/wiki/Volcano?a=b#c");
        untyped("ipv4", u"192.168.1.1"_s, "http://192.168.1.1");
        untyped("ipv6 and port", u"[::1]:80"_s, "http://[::1]:80");
        untyped("ipv6", u"[2001:db8::1]/x"_s, "http://[2001:db8::1]/x");
        untyped("cyrillic", u"пример.испытание"_s, "http://xn--e1afmkfd.xn--80akhbyknj4f");
        untyped("combining marks", u"हिन्दी.com"_s, "http://xn--j2bd4cyah0f.com");
        untyped("inner hyphens", u"my--site.a-b.org"_s, "http://my--site.a-b.org");
        untyped("digits", u"4chan.123abc"_s, "http://4chan.123abc");
        untyped("upper case", u"WikiPedia.ORG/Path"_s, "http://wikipedia.org/Path");
        untyped("surrounding space", u" \t wikipedia.org \n"_s, "http://wikipedia.org");
        untyped("lowest port", u"host:0"_s, "http://host:0");
        untyped("highest port", u"host:65535"_s, "http://host:65535");
        untyped("root path", u"host/"_s, "http://host/");
        untyped("query without path", u"host?q=1"_s, "http://host?q=1");
        untyped("fragment without path", u"host#top"_s, "http://host#top");
        untyped("empty query", u"host/?"_s, "http://host/?");
        untyped("question mark in fragment", u"host/#a?b"_s, "http://host/#a?b");
        untyped("escaped path", u"host/a%20b%2Fc"_s, "http://host/a%20b%2Fc");
        untyped("stray percent", u"host/100%"_s, "http://host/100%25");
        untyped("unicode path", u"host/ж"_s, "http://host/%D0%B6");
        untyped("url in query", u"host/?u=http://other/x"_s, "http://host/?u=http://other/x");
        untyped("url in path", u"host/http://other"_s, "http://host/http://other");
        untyped("at sign in path", u"host/@user"_s, "http://host/@user");
        untyped("longest label", QString(63, u'a'), "http://" + QByteArray(63, 'a'));

        typed("http", u"http://wikipedia.org"_s, "http://wikipedia.org");
        typed("https", u"https://wikipedia.org/x"_s, "https://wikipedia.org/x");
        typed("upper case scheme", u"HTTPS://wikipedia"_s, "https://wikipedia");
        typed("other scheme", u"gopher://host:70/1"_s, "gopher://host:70/1");
    }

    void addresses()
    {
        QFETCH(QString, text);
        const AddressResult result = parseAddress(text);
        const Address *address = std::get_if<Address>(&result);
        QVERIFY(address);
        QTEST(address->url.toEncoded(), "url");
        QTEST(address->schemeWasTyped, "schemeWasTyped");
    }

    void notAddresses_data()
    {
        QTest::addColumn<QString>("text");

        QTest::newRow("null") << QString();
        QTest::newRow("empty") << u""_s;
        QTest::newRow("blank") << u"  \t "_s;
        QTest::newRow("sentence") << u"how do volcanoes work"_s;
        QTest::newRow("sentence with a dot") << u"what is example.com"_s;
        QTest::newRow("line break after a question") << u"why? because\nx"_s;
        QTest::newRow("sentence with a slash") << u"either/or is fine"_s;
        QTest::newRow("space in path") << u"host/a b"_s;
        QTest::newRow("space in query") << u"host/?a b"_s;
        QTest::newRow("space in fragment") << u"host/#a b"_s;
        QTest::newRow("space with scheme") << u"http://host/a b"_s;
        QTest::newRow("no-break space in path") << u"host/a\u00a0b"_s;
        QTest::newRow("tab in path") << u"host/a\tb"_s;
        QTest::newRow("leading hyphen") << u"-bad.com"_s;
        QTest::newRow("trailing hyphen") << u"bad-.com"_s;
        QTest::newRow("IPv4, a part too high") << u"192.168.1.300"_s;
        QTest::newRow("IPv4, too many parts") << u"http://1.2.3.4.5/"_s;
        QTest::newRow("IPv4, the last of two too high") << u"1.16777216"_s;
        QTest::newRow("IPv4, no octal number") << u"1.2.3.08"_s;
        QTest::newRow("name that ends with a number") << u"volcano.1"_s;
        QTest::newRow("number too high") << u"4294967296"_s;
        QTest::newRow("empty label") << u"a..b"_s;
        QTest::newRow("leading dot") << u".com"_s;
        QTest::newRow("trailing dot") << u"example.com."_s;
        QTest::newRow("underscore") << u"a_b.com"_s;
        QTest::newRow("percent in host") << u"a%20b.com"_s;
        QTest::newRow("emoji host") << u"😀.com"_s;
        QTest::newRow("invalid utf-16") << QString(QChar(0xd800));
        QTest::newRow("line break in path") << u"host/a\nb"_s;
        QTest::newRow("label too long") << QString(64, u'a');
        QTest::newRow("name too long") << u"abcdefghi."_s.repeated(26) + u"com"_s;
        QTest::newRow("port too high") << u"host:99999"_s;
        QTest::newRow("port just too high") << u"host:65536"_s;
        QTest::newRow("empty port") << u"host:"_s;
        QTest::newRow("signed port") << u"host:+80"_s;
        QTest::newRow("two ports") << u"host:80:80"_s;
        QTest::newRow("javascript") << u"javascript:alert(1)"_s;
        QTest::newRow("file") << u"file:///etc/passwd"_s;
        QTest::newRow("about") << u"about:blank"_s;
        QTest::newRow("only a scheme") << u"http://"_s;
        QTest::newRow("scheme and port") << u"http://:80"_s;
        QTest::newRow("bad scheme") << u"1http://host"_s;
        QTest::newRow("no scheme before slashes") << u"//host/x"_s;
        QTest::newRow("path only") << u"/etc/passwd"_s;
        QTest::newRow("user and password") << u"user:password@host"_s;
        QTest::newRow("user and password with scheme") << u"http://user:password@host/"_s;
        QTest::newRow("user") << u"user@host"_s;
        QTest::newRow("ipv6 without brackets") << u"::1"_s;
        QTest::newRow("ipv6 not closed") << u"[::1"_s;
        QTest::newRow("ipv6 empty") << u"[]"_s;
        QTest::newRow("ipv6 malformed") << u"[1:2:3]"_s;
        QTest::newRow("ipv6 with zone") << u"[fe80::1%25eth0]"_s;
        QTest::newRow("ipv6 followed by text") << u"[::1]x"_s;
        QTest::newRow("ipv4 in brackets") << u"[127.0.0.1]"_s;
        QTest::newRow("future ip version") << u"[v1.a]"_s;
    }

    void notAddresses()
    {
        QFETCH(QString, text);
        QVERIFY(std::holds_alternative<NotAnAddress>(parseAddress(text)));
    }
};

QTEST_GUILESS_MAIN(TestAddressInput)
#include "tst_addressinput.moc"
