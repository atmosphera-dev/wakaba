// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "localpage.h"

#include <QFile>
#include <QRegularExpression>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

const QList<LocalPage> AllPages{
        LocalPage::NotAnAddress, LocalPage::NoSuchPlace, LocalPage::NoAnswer, LocalPage::Damaged,
        LocalPage::NotSafe,      LocalPage::Blocked,     LocalPage::Stopped,
};

const LocalPageDetails Details{
        .address = QUrl(u"https://fieldbook.example/earth/volcanoes?a=1&b=2"_s),
        .reason = u"Not for %1."_s,
        .profile = u"school"_s,
};

QString articleOf(const QString &page)
{
    static const QRegularExpression article(u"<article>.*</article>"_s,
                                            QRegularExpression::DotMatchesEverythingOption);
    return article.match(page).captured();
}

} // namespace

class TestLocalPage : public QObject
{
    Q_OBJECT

private slots:
    void fillsTemplates();
    void allowsOnlySitesAsLinks();
    void isComplete();
    void needsNothingFromOutside();
    void saysWhatItIsAbout();
    void escapes();
    void offersOtherPlaces();
    void hasNoWayAroundABadCertificate();
    void startPages();
    void fonts();
};

void TestLocalPage::fillsTemplates()
{
    QCOMPARE(filledTemplate(u"a {{x}} b {{y}}{{x}} {{none}}."_s,
                            {{u"x"_s, u"{{y}}"_s}, {u"y"_s, u"2"_s}}),
             u"a {{y}} b 2{{y}} ."_s);
    QCOMPARE(filledTemplate(u"{ {x} }"_s, {{u"x"_s, u"1"_s}}), u"{ {x} }"_s);
}

void TestLocalPage::allowsOnlySitesAsLinks()
{
    QCOMPARE(linkTarget(QUrl(u"http://a.example/b c"_s)), u"http://a.example/b%20c"_s);
    QCOMPARE(linkTarget(QUrl(u"javascript:alert(1)"_s)), QString());
    QCOMPARE(linkTarget(QUrl(u"file:///etc/passwd"_s)), QString());
    QCOMPARE(linkTarget({}), QString());
}

void TestLocalPage::isComplete()
{
    QStringList titles;
    for (const LocalPage page : AllPages) {
        const QString html = localPage(page, Details);
        QVERIFY(html.startsWith(u"<!doctype html>"_s));
        QVERIFY(!html.contains(u"{{"_s));
        QCOMPARE(html.count(u"<h1>"_s), 1);
        // Each font once.
        QCOMPARE(html.count(u"base64,AAEAAA"_s), 3);
        titles << localPageTitle(page, Details);
        QVERIFY(html.contains(u"<title>%1</title>"_s.arg(titles.last())));
    }
    QVERIFY(!titles.contains(QString()));
    QCOMPARE(localPageTitle(LocalPage::Blocked, Details), u"fieldbook.example"_s);
    QCOMPARE(titles.removeDuplicates(), 0);
}

void TestLocalPage::needsNothingFromOutside()
{
    QFile mark(QFINDTESTDATA("../assets/logo/wakaba_mark.svg"));
    QVERIFY(mark.open(QIODevice::ReadOnly));
    const QString image = u"url(data:image/svg+xml;base64,%1)"_s.arg(
            QString::fromLatin1(mark.readAll().toBase64()));
    static const QRegularExpression loads(u"<script|<link|<img|<iframe|@import|\\son\\w+="_s);
    static const QRegularExpression resource(u"(?:src|url)\\s*[=(:]\\s*[\"']?(?!url|data:)\\w"_s);
    for (const LocalPage page : AllPages) {
        const QString html = localPage(page, Details);
        QVERIFY(!html.contains(loads));
        QVERIFY(!html.contains(resource));
        QVERIFY(html.contains(u"content=\"default-src 'none'; style-src 'unsafe-inline'; "
                              "font-src data:; img-src data:\""_s));
        QCOMPARE(html.count(image), 1);
    }
}

void TestLocalPage::saysWhatItIsAbout()
{
    QVERIFY(localPage(LocalPage::NotAnAddress).contains(u"<h1>That is not an address</h1>"_s));
    for (const LocalPage page :
         {LocalPage::NoSuchPlace, LocalPage::NoAnswer, LocalPage::Damaged, LocalPage::NotSafe})
        QVERIFY(articleOf(localPage(page, Details)).contains(u"fieldbook.example"_s));
    // Where there is nothing to go back to, there is no link.
    LocalPageDetails blocked = Details;
    QVERIFY(articleOf(localPage(LocalPage::Blocked, blocked))
                    .contains(u"<h1>fieldbook.example</h1>\n<p>Not for <b>school</b>.</p>"_s));
    QVERIFY(!articleOf(localPage(LocalPage::Blocked, blocked)).contains(u"<a "_s));
    QVERIFY(!articleOf(localPage(LocalPage::Blocked, blocked)).contains(u"another profile"_s));
    blocked.back = QUrl(u"https://go-back.invalid/"_s);
    const QString withWayBack = articleOf(localPage(LocalPage::Blocked, blocked));
    QVERIFY(withWayBack.contains(u"<a class=\"back\" href=\"https://go-back.invalid/\">"_s));
    QVERIFY(withWayBack.contains(u"Go back</a>"_s));
    for (const LocalPage page : {LocalPage::Stopped, LocalPage::NoAnswer}) {
        QVERIFY(localPage(page, Details)
                        .contains(u"<a href=\"https://fieldbook.example/earth/volcanoes"
                                  "?a=1&amp;b=2\">"_s));
    }
}

void TestLocalPage::escapes()
{
    const LocalPageDetails nasty{
            .address = QUrl(u"https://a.example/\"><script>x</script>"_s),
            .reason = u"</p><script>\"{{style}}'%1"_s,
            .profile = u"<script>%1{{style}}"_s,
            .places = {{.name = u"</a><script>%1{{style}}"_s,
                        .picture = QUrl(u"data:image/png;base64,\"><script>"_s),
                        .link = QUrl(u"https://a.example/\"><script>"_s)},
                       {.name = u"x"_s,
                        .picture = QUrl(u"https://a.example/a.png"_s),
                        .link = QUrl(u"javascript:alert(1)"_s)}},
    };
    for (const LocalPage page : AllPages) {
        const QString article = articleOf(localPage(page, nasty));
        QVERIFY(!article.contains(u"<script"_s));
        QCOMPARE(article.count(u"<article>"_s), 1);
        QVERIFY(!article.contains(u"@font-face"_s));
    }
    QVERIFY(localPage(LocalPage::Blocked, nasty)
                    .contains(u"<p>&lt;/p&gt;&lt;script&gt;&quot;{{style}}'"
                              "<b>&lt;script&gt;%1{{style}}</b></p>"_s));
    const QString article = articleOf(localPage(LocalPage::Blocked, nasty));
    QVERIFY(article.contains(u"<span>&lt;/a&gt;&lt;script&gt;%1{{style}}</span>"_s));
    // Only pictures that are in the page, and only links to sites.
    QCOMPARE(article.count(u"<img"_s), 1);
    QVERIFY(article.contains(u"<a href=\"\"><span>x</span>"_s));
}

void TestLocalPage::offersOtherPlaces()
{
    LocalPageDetails details = Details;
    const QUrl picture(u"data:image/png;base64,AAAA"_s);
    details.places = {
            {.name = u"Guest"_s, .picture = picture, .link = QUrl(u"https://a.example/0"_s)},
            {.name = u"home"_s,
             .picture = picture,
             .locked = true,
             .link = QUrl(u"https://a.example/1"_s)}};
    const QString article = articleOf(localPage(LocalPage::Blocked, details));
    QVERIFY(article.contains(u"<h2>Open in another profile</h2>"_s));
    const qsizetype guest = article.indexOf(
            u"<a href=\"https://a.example/0\"><img alt=\"\" src=\"data:image/png;base64,AAAA\">"
            "<span>Guest</span>"_s);
    const qsizetype home = article.indexOf(u"<a class=\"locked\" href=\"https://a.example/1\">"_s);
    QVERIFY(guest > 0 && home > guest);
    QCOMPARE(article.count(u"Locked"_s), 1);
    QVERIFY(article.indexOf(u"Locked</span></a>"_s) > home);
}

void TestLocalPage::hasNoWayAroundABadCertificate()
{
    const QString article = articleOf(localPage(LocalPage::NotSafe, Details));
    QVERIFY(!article.contains(u"<a "_s));
    QVERIFY(!article.contains(u"<button"_s));
}

void TestLocalPage::startPages()
{
    const QString page = startPage(u"<volcano & me>"_s);
    QVERIFY(page.startsWith(u"<!doctype html>"_s));
    QVERIFY(page.contains(u"<h1>&lt;volcano &amp; me&gt; is unlocked</h1>"_s));
    QVERIFY(!page.contains(u"{{"_s) && !page.contains(u"SPDX"_s) && !page.contains(u"<script"_s));
    // All that it uses is beside it.
    static const QRegularExpression used(u"(?:src=\"|url\\()([^\")]*)"_s);
    QStringList files;
    for (const auto &match : used.globalMatch(page))
        files << match.captured(1);
    QCOMPARE(files, QStringList({u"WakabaSans.ttf"_s, u"WakabaSerif.ttf"_s, u"picture.png"_s}));
}

void TestLocalPage::fonts()
{
    QVERIFY(localFont(u"WakabaSans.ttf"_s).size() > 1000);
    QVERIFY(localFont(u"WakabaSerif.ttf"_s).size() > 1000);
    for (const QString &name : {u""_s, u"other.ttf"_s, u"../pages/start.html"_s, u"WakabaSans"_s})
        QVERIFY(localFont(name).isEmpty());
}

QTEST_APPLESS_MAIN(TestLocalPage)
#include "tst_localpage.moc"
