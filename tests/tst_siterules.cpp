// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "siterules.h"

#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestSiteRules : public QObject
{
    Q_OBJECT

private:
    static QUrl engineAddress(const char *text) { return QUrl::fromEncoded(text); }

private slots:
    void typed_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("site");

        QTest::newRow("domain") << u"google.com"_s << u"google.com"_s;
        QTest::newRow("subdomain") << u"classroom.google.com"_s << u"classroom.google.com"_s;
        QTest::newRow("spaces around") << u"  google.com\n"_s << u"google.com"_s;
        QTest::newRow("whole address") << u"https://classroom.google.com:443/u/0/h?hl=en#top"_s
                                       << u"classroom.google.com"_s;
        QTest::newRow("without a scheme") << u"google.com/maps"_s << u"google.com"_s;
        QTest::newRow("port") << u"search.home:8080"_s << u"search.home"_s;
        QTest::newRow("capital letters") << u"Classroom.Google.COM"_s << u"classroom.google.com"_s;
        QTest::newRow("dot at the end") << u"google.com."_s << u"google.com"_s;
        QTest::newRow("dot in an address") << u"https://google.com.:443/a."_s << u"google.com"_s;
        QTest::newRow("umlauts") << u"https://M\u00fcller.de/"_s << u"xn--mller-kva.de"_s;
        QTest::newRow("umlauts, encoded") << u"xn--mller-kva.de"_s << u"xn--mller-kva.de"_s;
        QTest::newRow("this computer") << u"localhost"_s << u"localhost"_s;
        QTest::newRow("this computer, port") << u"http://localhost:3000/"_s << u"localhost"_s;
        QTest::newRow("IPv4") << u"192.168.1.20"_s << u"192.168.1.20"_s;
        QTest::newRow("IPv6") << u"[2001:DB8:0::1]"_s << u"2001:db8::1"_s;
        QTest::newRow("IPv6 without brackets") << u"::1"_s << u"::1"_s;
        QTest::newRow("IPv6 in an address") << u"http://[::1]:80/a"_s << u"::1"_s;

        QTest::newRow("nothing") << u" "_s << QString();
        QTest::newRow("words") << u"no games"_s << QString();
        QTest::newRow("two dots") << u"google.com.."_s << QString();
        QTest::newRow("empty part") << u"google..com"_s << QString();
        QTest::newRow("only a dot") << u"."_s << QString();
        QTest::newRow("pattern") << u"*.google.com"_s << QString();
        QTest::newRow("mail address") << u"kid@google.com"_s << QString();
        QTest::newRow("numbers and colons") << u"1:2:3"_s << QString();
    }
    void typed()
    {
        QFETCH(QString, text);
        QFETCH(QString, site);
        QCOMPARE(siteFromText(text).value_or(QString()), site);
        // What is kept stays the same when it is read again.
        if (!site.isEmpty())
            QCOMPARE(siteFromText(site), std::optional(site));
    }

    void shown()
    {
        QCOMPARE(siteToShow(u"xn--mller-kva.de"_s), u"m\u00fcller.de"_s);
        QCOMPARE(siteToShow(u"google.com"_s), u"google.com"_s);
        QCOMPARE(siteToShow(u"::1"_s), u"::1"_s);
    }

    void answers_data()
    {
        QTest::addColumn<QStringList>("blocked");
        QTest::addColumn<QStringList>("allowed");
        QTest::addColumn<QByteArray>("address");
        QTest::addColumn<SiteAnswer>("page");
        QTest::addColumn<SiteAnswer>("part");

        using enum SiteAnswer;
        const QStringList none;
        const QStringList google{u"google.com"_s};
        const QStringList school{u"accounts.google.com"_s, u"classroom.google.com"_s};
        const auto row = [](const char *name, const QStringList &blocked,
                            const QStringList &allowed, const char *address, SiteAnswer page,
                            SiteAnswer part) {
            QTest::newRow(name) << blocked << allowed << QByteArray(address) << page << part;
        };
        row("no lists", none, none, "https://google.com/", Opens, Opens);

        row("blocked", google, none, "https://google.com/", Blocked, Blocked);
        row("blocked, subdomain", google, none, "https://docs.google.com/a", Blocked, Blocked);
        row("blocked, other site", google, none, "https://notgoogle.com/", Opens, Opens);
        row("blocked, site in another", google, none, "https://google.com.example/", Opens, Opens);
        row("blocked, only named", google, none, "https://example.com/?u=google.com", Opens, Opens);
        row("blocked, as a user", google, none, "https://google.com@example.com/", Opens, Opens);
        row("blocked, behind a user", google, none, "https://example.com@google.com/", Blocked,
            Blocked);
        row("blocked, dot at the end", google, none, "https://google.com./", Blocked, Blocked);
        row("blocked, port", google, none, "http://google.com:8080/", Blocked, Blocked);
        row("blocked, socket", google, none, "wss://chat.google.com/", Blocked, Blocked);
        row("blocked, made by the page", google, none, "blob:https://google.com/1-2", Blocked,
            Blocked);
        row("blocked, source of it", google, none, "view-source:https://google.com/", Blocked,
            Blocked);
        row("blocked, underscore", google, none, "https://a_b.google.com/", Blocked, Blocked);
        row("blocked, umlauts", {u"xn--mller-kva.de"_s}, none, "https://xn--mller-kva.de/", Blocked,
            Blocked);
        row("blocked, IP address", {u"10.0.0.1"_s}, none, "http://10.0.0.1/", Blocked, Blocked);
        row("blocked, IPv6", {u"::1"_s}, none, "http://[::1]:80/", Blocked, Blocked);
        row("blocked, no site", google, none, "about:blank", Opens, Opens);
        row("blocked, data", google, none, "data:text/html,google.com", Opens, Opens);
        row("blocked, no address", google, none, "", Opens, Opens);
        row("blocked, not understood", google, none, "http://a b/", Blocked, Blocked);

        row("allowed", none, school, "https://classroom.google.com/u/0", Opens, Opens);
        row("allowed, subdomain", none, google, "https://classroom.google.com/", Opens, Opens);
        row("allowed, not the domain", none, school, "https://google.com/", NotAllowed, Opens);
        row("allowed, not a neighbor", none, school, "https://docs.google.com/", NotAllowed, Opens);
        row("allowed, another site", none, school, "https://youtube.com/embed/1", NotAllowed,
            Opens);
        row("allowed, no site", none, school, "about:blank", Opens, Opens);
        row("allowed, not understood", none, school, "http://a b/", NotAllowed, Opens);

        row("both, exactly allowed", google, school, "https://classroom.google.com/", Opens, Opens);
        row("both, below that", google, school, "https://a.classroom.google.com/", Opens, Opens);
        row("both, blocked", google, school, "https://docs.google.com/", Blocked, Blocked);
        row("both, in neither", google, school, "https://example.com/", NotAllowed, Opens);
        row("both, exactly blocked", {u"docs.google.com"_s}, google, "https://docs.google.com/",
            Blocked, Blocked);
        row("both, otherwise allowed", {u"docs.google.com"_s}, google, "https://google.com/", Opens,
            Opens);
        // Can't be entered, but whoever says no wins then.
        row("the same in both", google, google, "https://google.com/", Blocked, Blocked);
    }
    void answers()
    {
        QFETCH(QStringList, blocked);
        QFETCH(QStringList, allowed);
        QFETCH(QByteArray, address);
        const SiteLists lists{.blocked = blocked, .allowed = allowed};
        QTEST(answerForPage(lists, engineAddress(address)), "page");
        QTEST(answerForPart(lists, engineAddress(address)), "part");
    }

    void forTheEngine_data()
    {
        QTest::addColumn<SiteLists>("lists");
        QTest::addColumn<QStringList>("sites");
        QTest::addColumn<QString>("filters");
        const auto row = [](const char *name, const SiteLists &lists, const QStringList &sites,
                            const QStringList &filters) {
            QTest::newRow(name) << lists << sites << filters.join(u'\n');
        };
        const QString google = u"google.com"_s;
        const QString classroom = u"classroom.google.com"_s;
        row("nothing", {}, {}, {});
        row("only allowed", {.allowed = {google}}, {}, {});
        row("blocked", {.blocked = {google, u"10.0.0.1"_s}}, {google, u"10.0.0.1"_s},
            {u"||google.com^$websocket"_s, u"||10.0.0.1^$websocket"_s});
        row("others allowed", {.blocked = {google}, .allowed = {u"school.example"_s}}, {google},
            {u"||google.com^$websocket"_s});
        row("allowed below", {.blocked = {google}, .allowed = {classroom}}, {},
            {u"||google.com^$websocket"_s, u"@@||classroom.google.com^$websocket"_s});
        row("blocked below", {.blocked = {classroom}, .allowed = {google}}, {classroom},
            {u"||classroom.google.com^$websocket,important"_s});
        row("the same beginning", {.blocked = {google}, .allowed = {u"notgoogle.com"_s}}, {google},
            {u"||google.com^$websocket"_s});
    }
    void forTheEngine()
    {
        QFETCH(SiteLists, lists);
        QTEST(sitesWithoutExceptions(lists), "sites");
        QTEST(socketFilters(lists), "filters");
    }

    void wholeSites_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<bool>("isWhole");
        const auto row = [](const QString &text, bool isWhole) {
            QTest::newRow(qPrintable(text)) << text << isWhole;
        };
        for (const QString &text :
             {u"google.com"_s, u"classroom.google.com"_s, u"bbc.co.uk"_s, u"kid.github.io"_s,
              u"b\u00fccher.de"_s, u"localhost"_s, u"school.localhost"_s, u"search.home"_s,
              u"192.168.1.20"_s, u"[2001:db8::1]"_s, u"::1"_s, u"http://localhost:3000/"_s})
            row(text, true);
        for (const QString &text :
             {u"google"_s, u"com"_s, u"https://google/"_s, u"co.uk"_s, u"CO.UK."_s, u"github.io"_s,
              u"\u0440\u0444"_s, u"\u516c\u53f8.cn"_s})
            row(text, false);
    }
    void wholeSites()
    {
        QFETCH(QString, text);
        const auto site = siteFromText(text);
        QVERIFY(site);
        QTEST(isWholeSite(*site), "isWhole");
    }

    // From before single words were refused.
    void singleWordsInAListStillCount()
    {
        const SiteLists lists = siteListsFromText(uR"({"allowed":["google"],"blocked":["com"]})"_s);
        QVERIFY(lists.areReadable());
        QCOMPARE(answerForPage(lists, engineAddress("https://google/")), SiteAnswer::Opens);
        QCOMPARE(answerForPage(lists, engineAddress("https://google.com/")), SiteAnswer::Blocked);
    }

    void unreadable()
    {
        const SiteLists lists = siteListsFromText(u"nonsense"_s);
        QVERIFY(!lists.areReadable());
        QVERIFY(!lists.areEmpty());
        for (const char *address : {"https://google.com/", "http://localhost/", "http://a b/"}) {
            QCOMPARE(answerForPage(lists, engineAddress(address)), SiteAnswer::Unknown);
            QCOMPARE(answerForPart(lists, engineAddress(address)), SiteAnswer::Unknown);
        }
        QCOMPARE(answerForPage(lists, engineAddress("about:blank")), SiteAnswer::Opens);
    }

    void aSiteIsOnlyInOneList()
    {
        SiteLists lists;
        QVERIFY(lists.areEmpty());
        lists.block(u"google.com"_s);
        lists.block(u"google.com"_s);
        QCOMPARE(lists.blocked, QStringList{u"google.com"_s});
        lists.allow(u"google.com"_s);
        QCOMPARE(lists.allowed, QStringList{u"google.com"_s});
        QVERIFY(lists.blocked.isEmpty());
        lists.block(u"google.com"_s);
        QVERIFY(lists.allowed.isEmpty());
        lists.remove(u"google.com"_s);
        QVERIFY(lists.areEmpty());
    }

    void kept()
    {
        SiteLists lists;
        QCOMPARE(siteListsFromText(siteListsToText(lists)), lists);
        lists.block(u"youtube.com"_s);
        lists.allow(u"classroom.google.com"_s);
        lists.allow(u"::1"_s);
        QCOMPARE(siteListsFromText(siteListsToText(lists)), lists);
    }

    void keptWithoutUnderstanding_data()
    {
        QTest::addColumn<QString>("text");
        QTest::newRow("nothing") << QString();
        QTest::newRow("no lists") << u"{}"_s;
        QTest::newRow("one list") << uR"({"blocked":[]})"_s;
        QTest::newRow("a newer rule") << uR"({"allowed":[],"blocked":[],"times":[]})"_s;
        QTest::newRow("no list") << uR"({"allowed":"google.com","blocked":[]})"_s;
        QTest::newRow("no text") << uR"({"allowed":[1],"blocked":[]})"_s;
        QTest::newRow("no site") << uR"({"allowed":[],"blocked":["*.google.com"]})"_s;
        QTest::newRow("cut off") << uR"({"allowed":[],"blocked":["google.com")"_s;
    }
    void keptWithoutUnderstanding()
    {
        QFETCH(QString, text);
        SiteLists lists = siteListsFromText(text);
        QVERIFY(!lists.areReadable());
        // A change of something else must not make empty lists of it.
        if (!text.isEmpty())
            QCOMPARE(siteListsToText(lists), text);
        QVERIFY(!siteListsFromText(siteListsToText(lists)).areReadable());
    }
};

QTEST_APPLESS_MAIN(TestSiteRules)
#include "tst_siterules.moc"
