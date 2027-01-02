// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ownpages.h"

#include "include/cef_api_hash.h"

#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestOwnPages : public QObject
{
    Q_OBJECT

private:
    using Source = OwnPages::Source;

    const QUrl m_site{u"https://site.example/a?b#c"_s};
    const QUrl m_other{u"https://other.example/"_s};

    // The pages with an engine that does what a test says.
    struct Setup
    {
        QList<QUrl> loaded;
        QList<QUrl> followed;
        QList<QUrl> refused;
        int wentBack = 0;
        QList<OtherPlaces::Place> places;
        QList<std::pair<QString, QUrl>> chosen;
        QList<std::pair<QUrl, std::function<void(bool)>>> questions;
        QList<QUrl> messages;
        int changes = 0;
        OwnPages pages{{
                .load = [this](const QUrl &address) { loaded << address; },
                .followed = [this](const QUrl &address) { followed << address; },
                .refused = [this](const QUrl &address) { refused << address; },
                .wentBack = [this] { ++wentBack; },
                .placesAsked = [this](OtherPlaces &others) { others.list = places; },
                .placeChosen = [this](const OtherPlaces::Place &place,
                                      const QUrl &site) { chosen.append({place.name, site}); },
                .damageAsked =
                        [this](const QUrl &site, const std::function<void(bool)> &answer) {
                            questions.append({site, answer});
                        },
                .engineSaid = [this](const QUrl &address) { messages << address; },
                .changed = [this] { ++changes; },
        }};

        // Goes somewhere, as far as the answer. True when it came from Wakaba.
        bool request(const QUrl &address)
        {
            return pages.allows(address, Source::Wakaba) && pages.answers()->handlerFor(address);
        }
        void failAt(const QUrl &address, cef_errorcode_t problem = ERR_NAME_NOT_RESOLVED)
        {
            request(address);
            pages.failed(problem, address);
        }
        // Until the page about the problem is there.
        void showProblem(const QUrl &address)
        {
            failAt(address);
            request(loaded.last());
            pages.arrived(loaded.last());
        }
    };

    // Both addresses the way somebody wrote them, and the way the engine tells about them.
    static void attempts()
    {
        QTest::addColumn<QUrl>("first");
        QTest::addColumn<QUrl>("otherwise");
        QTest::addColumn<QUrl>("site");
        QTest::addColumn<QUrl>("other");

        const auto row = [](const char *name, const QString &wanted, const QString &told) {
            QTest::newRow(name) << QUrl(u"https://"_s + wanted) << QUrl(u"http://"_s + wanted)
                                << QUrl(u"https://"_s + told) << QUrl(u"http://"_s + told);
        };
        row("path", u"site.example/a?b#c"_s, u"site.example/a?b#c"_s);
        row("no path", u"site.example"_s, u"site.example/"_s);
        row("no path, a question", u"site.example?b"_s, u"site.example/?b"_s);
        row("capitals", u"Site.EXAMPLE"_s, u"site.example/"_s);
        row("port", u"site.example:8080"_s, u"site.example:8080/"_s);
        row("name that isn't ASCII", u"m\u00fcnchen.example"_s, u"xn--mnchen-3ya.example/"_s);
        QTest::newRow("usual ports")
                << QUrl(u"https://site.example:443"_s) << QUrl(u"http://site.example:80"_s)
                << QUrl(u"https://site.example/"_s) << QUrl(u"http://site.example/"_s);
    }

private slots:
    void initTestCase()
    {
        // Answers are made of the engine's values, and those need to know its version.
        QVERIFY(cef_api_hash(CEF_API_VERSION, 0));
    }

    void problems_data()
    {
        QTest::addColumn<cef_errorcode_t>("problem");
        QTest::addColumn<std::optional<LocalPage>>("page");

        const auto row = [](const char *name, cef_errorcode_t problem,
                            std::optional<LocalPage> page) {
            QTest::newRow(name) << problem << page;
        };
        row("no such name", ERR_NAME_NOT_RESOLVED, LocalPage::NoSuchPlace);
        row("refused", ERR_CONNECTION_REFUSED, LocalPage::NoAnswer);
        row("no network", ERR_INTERNET_DISCONNECTED, LocalPage::NoAnswer);
        row("network process ended", ERR_FAILED, LocalPage::NoAnswer);
        row("too slow", ERR_CONNECTION_TIMED_OUT, LocalPage::NoAnswer);
        row("closed at once", ERR_EMPTY_RESPONSE, LocalPage::NoAnswer);
        row("port of something else", ERR_UNSAFE_PORT, LocalPage::NoAnswer);
        row("no encryption there", ERR_SSL_PROTOCOL_ERROR, LocalPage::NoAnswer);
        row("another name", ERR_CERT_COMMON_NAME_INVALID, LocalPage::NotSafe);
        row("too old", ERR_CERT_DATE_INVALID, LocalPage::NotSafe);
        row("signed by nobody", ERR_CERT_AUTHORITY_INVALID, LocalPage::NotSafe);
        row("another key", ERR_SSL_PINNED_KEY_NOT_IN_CERT_CHAIN, LocalPage::NotSafe);
        row("in a circle", ERR_TOO_MANY_REDIRECTS, std::nullopt);
        row("blocked", ERR_BLOCKED_BY_CLIENT, std::nullopt);
        row("empty error page", ERR_HTTP_RESPONSE_CODE_FAILURE, std::nullopt);
    }
    void problems()
    {
        QFETCH(cef_errorcode_t, problem);
        QTEST(pageAbout(problem), "page");
    }

    void showsAProblem()
    {
        Setup setup;
        setup.failAt(m_site);
        const QUrl page = OwnPages::addressOf(LocalPage::NoSuchPlace, m_site);
        QCOMPARE(setup.loaded, QList<QUrl>{page});
        QVERIFY(setup.pages.isComing());
        QVERIFY(!setup.pages.isShown());
        QVERIFY(!setup.pages.isEngineMessage());

        QVERIFY(setup.request(page));
        setup.pages.arrived(page);
        QVERIFY(!setup.pages.isComing());
        QVERIFY(setup.pages.isShown());

        // Reload, and coming back to it, asks the site again.
        QVERIFY(!setup.pages.allows(page, Source::Wakaba));
        QCOMPARE(setup.followed, QList<QUrl>{m_site});
        QVERIFY(!setup.request(m_site));
        setup.pages.arrived(m_site);
        QVERIFY(!setup.pages.isShown());
    }

    void worthAnotherScheme_data()
    {
        QTest::addColumn<cef_errorcode_t>("problem");
        QTest::addColumn<bool>("worth");

        const auto row = [](const char *name, cef_errorcode_t problem, bool worth) {
            QTest::newRow(name) << problem << worth;
        };
        row("refused", ERR_CONNECTION_REFUSED, true);
        row("reset", ERR_CONNECTION_RESET, true);
        row("closed", ERR_CONNECTION_CLOSED, true);
        row("too slow", ERR_CONNECTION_TIMED_OUT, true);
        row("no way there", ERR_ADDRESS_UNREACHABLE, true);
        row("no encryption there", ERR_SSL_PROTOCOL_ERROR, true);
        // The same name and the same network would be asked again.
        row("no such name", ERR_NAME_NOT_RESOLVED, false);
        row("no network", ERR_INTERNET_DISCONNECTED, false);
        // Something answered.
        row("empty answer", ERR_EMPTY_RESPONSE, false);
        row("in a circle", ERR_TOO_MANY_REDIRECTS, false);
        row("another name", ERR_CERT_COMMON_NAME_INVALID, false);
        row("too old", ERR_CERT_DATE_INVALID, false);
        row("signed by nobody", ERR_CERT_AUTHORITY_INVALID, false);
        row("another key", ERR_SSL_PINNED_KEY_NOT_IN_CERT_CHAIN, false);
        row("old encryption", ERR_SSL_VERSION_OR_CIPHER_MISMATCH, false);
        row("given up", ERR_ABORTED, false);
    }
    void worthAnotherScheme()
    {
        QFETCH(cef_errorcode_t, problem);
        QTEST(isWorthAnotherScheme(problem), "worth");
    }

    void triesTheOtherAddress_data() { attempts(); }
    void triesTheOtherAddress()
    {
        QFETCH(QUrl, first);
        QFETCH(QUrl, otherwise);
        QFETCH(QUrl, site);
        QFETCH(QUrl, other);
        Setup setup;
        setup.pages.setAttempts(first, otherwise);
        setup.failAt(site, ERR_CONNECTION_REFUSED);
        // Loaded once more, to be sent on to the other one.
        QCOMPARE(setup.loaded, QList<QUrl>{site});
        QVERIFY(setup.pages.isComing());
        QVERIFY(setup.request(site));
        QVERIFY(setup.pages.allows(other, Source::Redirect));
        QVERIFY(!setup.pages.answers()->handlerFor(other));
        setup.pages.arrived(other);
        QVERIFY(!setup.pages.isComing());
        QVERIFY(!setup.pages.isShown());

        // A page was there, so a problem with its address is one like all others.
        setup.failAt(site, ERR_CONNECTION_REFUSED);
        QVERIFY(setup.request(setup.loaded.last()));
        setup.pages.arrived(setup.loaded.last());
        QVERIFY(setup.pages.isShown());
    }

    void neitherAddressAnswers_data() { attempts(); }
    void neitherAddressAnswers()
    {
        QFETCH(QUrl, first);
        QFETCH(QUrl, otherwise);
        QFETCH(QUrl, site);
        QFETCH(QUrl, other);
        Setup setup;
        setup.pages.setAttempts(first, otherwise);
        const auto failBoth = [&] {
            setup.loaded.clear();
            setup.pages.failed(ERR_CONNECTION_REFUSED, site);
            setup.request(site);
            setup.pages.allows(other, Source::Redirect);
            setup.pages.failed(ERR_CONNECTION_REFUSED, other);
            const QUrl page = OwnPages::addressOf(LocalPage::NoAnswer, other);
            QCOMPARE(setup.loaded, QList<QUrl>({site, page}));
            QVERIFY(setup.pages.isComing());
            QVERIFY(setup.request(page));
            setup.pages.arrived(page);
            QVERIFY(setup.pages.isShown());
        };
        setup.request(site);
        failBoth();

        // Trying again asks both again, in the same order.
        QVERIFY(!setup.pages.allows(other, Source::Page));
        QCOMPARE(setup.followed, QList<QUrl>{other});
        QVERIFY(setup.request(other));
        QVERIFY(setup.pages.allows(site, Source::Redirect));
        failBoth();
    }

    void noOtherAddress_data()
    {
        QTest::addColumn<QUrl>("first");
        QTest::addColumn<cef_errorcode_t>("problem");
        QTest::addColumn<QUrl>("failed");

        QTest::newRow("bad certificate") << m_site << ERR_CERT_AUTHORITY_INVALID << m_site;
        QTest::newRow("bad certificate, no path")
                << QUrl(u"https://site.example"_s) << ERR_CERT_AUTHORITY_INVALID
                << QUrl(u"https://site.example/"_s);
        // The site sent the kid there, and it must be that one.
        QTest::newRow("somewhere else")
                << m_site << ERR_CONNECTION_REFUSED << QUrl(u"https://elsewhere.example/"_s);
    }
    void noOtherAddress()
    {
        QFETCH(QUrl, first);
        QFETCH(cef_errorcode_t, problem);
        QFETCH(QUrl, failed);
        Setup setup;
        setup.pages.setAttempts(first, QUrl(u"http://site.example/"_s));
        setup.request(first);
        setup.pages.failed(problem, failed);
        const QUrl page = OwnPages::addressOf(pageAbout(problem).value(), failed);
        QCOMPARE(setup.loaded, QList<QUrl>{page});
        QVERIFY(setup.request(page));
        setup.pages.arrived(page);
        QVERIFY(setup.pages.isShown());
    }

    void otherProblemsStayWithTheEngine()
    {
        Setup setup;
        setup.failAt(m_site, ERR_TOO_MANY_REDIRECTS);
        QVERIFY(setup.loaded.isEmpty());
        QVERIFY(!setup.pages.isComing());
        QVERIFY(setup.pages.isEngineMessage());
        QCOMPARE(setup.changes, 1);
        QCOMPARE(setup.messages, QList<QUrl>{m_site});
        // It stays when something else is given up.
        setup.failAt(m_other, ERR_ABORTED);
        QVERIFY(setup.pages.isEngineMessage());
        QCOMPARE(setup.messages, QList<QUrl>{m_site});
        setup.request(m_site);
        setup.pages.arrived(m_site);
        QVERIFY(!setup.pages.isEngineMessage());
        QCOMPARE(setup.changes, 2);
    }

    void damagedOrRefused_data()
    {
        QTest::addColumn<bool>("isDamaged");
        QTest::addColumn<LocalPage>("page");
        QTest::newRow("damaged") << true << LocalPage::Damaged;
        QTest::newRow("a firewall") << false << LocalPage::NoAnswer;
    }

    // Alloy has one answer for both.
    void damagedOrRefused()
    {
        QFETCH(bool, isDamaged);
        QFETCH(LocalPage, page);
        Setup setup;
        setup.failAt(m_site, ERR_NETWORK_ACCESS_DENIED);
        QCOMPARE(setup.questions.size(), 1);
        QCOMPARE(setup.questions.first().first, m_site);
        // Nobody sees the engine's message meanwhile.
        QVERIFY(setup.pages.isComing());
        QVERIFY(setup.loaded.isEmpty());
        QVERIFY(setup.messages.isEmpty());
        setup.questions.first().second(isDamaged);
        const QUrl address = OwnPages::addressOf(page, m_site);
        QCOMPARE(setup.loaded, QList<QUrl>{address});
        QVERIFY(setup.request(address));
        setup.pages.arrived(address);
        QVERIFY(setup.pages.isShown());
        // Seeing it again asks the site again. By then it may be forgotten.
        QVERIFY(!setup.pages.allows(address, Source::Wakaba));
        QCOMPARE(setup.followed, QList<QUrl>{m_site});
    }

    void answerAboutDamageComesTooLate()
    {
        Setup setup;
        setup.failAt(m_site, ERR_NETWORK_ACCESS_DENIED);
        setup.pages.cancel();
        setup.request(m_other);
        setup.questions.first().second(true);
        QVERIFY(setup.loaded.isEmpty());
        setup.pages.arrived(m_other);
        QVERIFY(!setup.pages.isShown());
    }

    void goingBack_data()
    {
        QTest::addColumn<QStringList>("history");
        QTest::addColumn<int>("steps");
        const QString a = u"https://a.example/"_s;
        const QString b = u"https://b.example/"_s;
        const auto failed = [](const QString &site) {
            return OwnPages::addressOf(LocalPage::NoSuchPlace, QUrl(site)).toString();
        };
        const QString typed = OwnPages::notAnAddress().toString();
        const QString closed = OwnPages::closedAddress(QUrl(b)).toString();
        QTest::newRow("nothing") << QStringList() << 0;
        QTest::newRow("only this") << QStringList{a} << 0;
        QTest::newRow("new tab") << QStringList{u"about:blank"_s, a} << 0;
        QTest::newRow("a page") << QStringList{a, b} << 1;
        QTest::newRow("from a problem") << QStringList{a, b, failed(b)} << 2;
        QTest::newRow("only a problem") << QStringList{b, failed(b)} << 0;
        QTest::newRow("tried twice") << QStringList{a, b, failed(b), b, failed(b)} << 4;
        QTest::newRow("past a problem") << QStringList{a, b, failed(b), b} << 3;
        QTest::newRow("no try in the history") << QStringList{a, failed(b)} << 1;
        // It was there before it was gone.
        QTest::newRow("earlier visit") << QStringList{a, b, failed(b), a, failed(a)} << 4;
        QTest::newRow("not an address") << QStringList{typed, a} << 1;
        QTest::newRow("from there") << QStringList{a, typed} << 1;
        QTest::newRow("refused") << QStringList{a, closed, b} << 2;
        QTest::newRow("refused later") << QStringList{b, closed, a} << 2;
    }
    void goingBack()
    {
        QFETCH(QStringList, history);
        QFETCH(int, steps);
        const QList<QUrl> addresses = QUrl::fromStringList(history);
        const auto all = [](const QUrl &) { return true; };
        QCOMPARE(OwnPages::stepsBack(addresses, false, all), steps);
        // Some sites may not be shown.
        QCOMPARE(OwnPages::stepsBack({m_site, m_other}, false,
                                     [&](const QUrl &site) { return site != m_site; }),
                 0);
        QCOMPARE(OwnPages::stepsBack({m_site, m_other}, true, all), 1);
    }

    // Leaving before the page arrives is no problem of the site.
    void givenUp()
    {
        Setup setup;
        setup.failAt(m_site, ERR_ABORTED);
        QVERIFY(setup.loaded.isEmpty());
        // Nor is what goes wrong when part of the page is there.
        setup.request(m_site);
        setup.pages.arrived(m_site);
        QVERIFY(setup.pages.failed(ERR_CONNECTION_RESET, m_site));
        QVERIFY(setup.loaded.isEmpty());
    }

    void linksOfAnOwnPage()
    {
        Setup setup;
        setup.showProblem(m_site);
        // The page's link has no "#c", which would be a jump inside the page.
        const QUrl link(u"https://site.example/a?b"_s);
        QVERIFY(!setup.pages.allows(link, Source::Page));
        QCOMPARE(setup.followed, QList<QUrl>{m_site});
        for (const QUrl &elsewhere : {m_other, QUrl(u"https://site.example/"_s)}) {
            QVERIFY(!setup.pages.allows(elsewhere, Source::Page));
            QVERIFY(setup.pages.allows(elsewhere, Source::Wakaba));
        }
        QCOMPARE(setup.followed.size(), 1);
        QCOMPARE(setup.loaded.size(), 1);
    }

    // The page that a new tab begins with. Only Wakaba goes there, and from there links lead
    // anywhere.
    void startPage()
    {
        const QUrl start = StartPage::address();
        Setup setup;
        QVERIFY(!setup.pages.allows(start, Source::Page));
        QVERIFY(!setup.pages.allows(start, Source::Redirect));
        QVERIFY(setup.pages.allows(start, Source::Wakaba));
        setup.pages.arrived(start);
        QVERIFY(!setup.pages.isShown());
        QVERIFY(setup.pages.allows(m_site, Source::Page));
        QVERIFY(!OwnPages::isForSites(start));
        QCOMPARE(OwnPages::addressToShow(start), QString());
        QCOMPARE(OwnPages::titleToShow(u"page://start"_s), QString());
        QCOMPARE(OwnPages::titleToShow(u"page://start is its name"_s),
                 u"page://start is its name"_s);
        // Back leads there, as to any page.
        QCOMPARE(OwnPages::stepsBack({start, m_site}, false, [](const QUrl &) { return true; }), 1);
    }

    // The picture beside the start page is only for the view that is there.
    void filesOfTheStartPage()
    {
        using Asker = StartPage::Asker;
        const auto start = std::make_shared<StartPage>();
        start->setUsual("<h1>x</h1>", "picture");
        const QUrl picture = StartPage::address().resolved(QUrl(u"picture.png"_s));
        const CefRefPtr<OwnPageAnswers> answers =
                new OwnPageAnswers(std::make_shared<SiteGate>(), start);
        const auto gets = [&](const QUrl &address, Asker asker) {
            return answers->startPageHandler(address, asker)
                           ->GetResourceHandler(nullptr, nullptr, nullptr)
                    != nullptr;
        };
        QVERIFY(!gets(picture, Asker::Page));
        QVERIFY(gets(StartPage::address(), Asker::View));
        QVERIFY(gets(picture, Asker::Page) && !gets(picture, Asker::Other));
        answers->pageArrived(StartPage::address());
        QVERIFY(gets(picture, Asker::Page));
        answers->pageArrived(m_site);
        QVERIFY(!gets(picture, Asker::Page));
        // Without a profile there is none.
        const CefRefPtr<OwnPageAnswers> none = new OwnPageAnswers;
        QVERIFY(!none->startPageHandler(StartPage::address(), Asker::View)
                         ->GetResourceHandler(nullptr, nullptr, nullptr));
    }

    void linksOfASite()
    {
        Setup setup;
        setup.request(m_site);
        setup.pages.arrived(m_site);
        QVERIFY(setup.pages.allows(m_other, Source::Page));
    }

    void notAnAddress()
    {
        Setup setup;
        const QUrl address = OwnPages::notAnAddress();
        QVERIFY(!OwnPages::isForSites(address));
        QVERIFY(!OwnPages::isForSites(QUrl(address.toString() + u"#here"_s)));
        for (const char *link : {"https://go-back.invalid/?a", "https://open-there.invalid/0?a",
                                 "wakaba:closed?https%3A%2F%2Fsite.example%2F"})
            QVERIFY(!OwnPages::isForSites(QUrl::fromEncoded(link)));
        QVERIFY(OwnPages::isForSites(QUrl(u"https://example.org/"_s)));
        setup.showProblem(m_other);
        // Also a second time, for Back and Reload.
        for (int visit = 0; visit < 2; ++visit) {
            QVERIFY(setup.request(address));
            setup.pages.arrived(address);
            QVERIFY(setup.pages.isShown());
        }
        // No way out, not even to what the page before it was about.
        QVERIFY(!setup.pages.allows(m_other, Source::Page));
        // Sites can't show it.
        setup.request(m_site);
        setup.pages.arrived(m_site);
        QVERIFY(!setup.pages.allows(address, Source::Page));
        QVERIFY(!setup.pages.allows(address, Source::Redirect));
        QVERIFY(setup.followed.isEmpty());
    }

    void stopped()
    {
        Setup setup;
        QVERIFY(setup.pages.showStopped(m_site));
        const QUrl page = OwnPages::addressOf(LocalPage::Stopped, m_site);
        QCOMPARE(setup.loaded, QList<QUrl>{page});
        // Once more while it is coming or shown: then there is nothing left to show.
        QVERIFY(!setup.pages.showStopped(m_site));
        QVERIFY(setup.request(page));
        setup.pages.arrived(page);
        QVERIFY(!setup.pages.showStopped(m_site));
        QCOMPARE(setup.loaded.size(), 1);

        Setup other;
        QVERIFY(!other.pages.showStopped(QUrl(u"about:blank"_s)));
        QVERIFY(!other.pages.showStopped(QUrl()));
    }

    // The kid was faster than the page.
    void cancelled()
    {
        Setup setup;
        setup.failAt(m_site);
        setup.pages.cancel();
        QVERIFY(!setup.pages.isComing());
        QVERIFY(!setup.request(m_site));
    }

    // Never in a circle.
    void ownPageFails()
    {
        Setup setup;
        setup.failAt(m_site);
        QVERIFY(setup.request(setup.loaded.last()));
        QVERIFY(!setup.pages.failed(ERR_FAILED, setup.loaded.last()));
        QVERIFY(!setup.pages.isComing());
        QCOMPARE(setup.loaded.size(), 1);
    }

    // A site that answers from somewhere else, while an own page is still shown.
    void redirect()
    {
        Setup setup;
        setup.showProblem(m_site);
        QVERIFY(!setup.request(m_site));
        QVERIFY(setup.pages.allows(m_other, Source::Redirect));
        QVERIFY(setup.pages.isShown());
        setup.pages.arrived(m_other);
        QVERIFY(!setup.pages.isShown());
    }

    // Alloy had the earlier page already when the kid asked for another one. The newer one is
    // still on its way then, and keeps all that belongs to it.
    void earlierPageArrivesLate_data()
    {
        QTest::addColumn<bool>("hasBegun");
        QTest::newRow("before Alloy has begun with the newer") << false;
        QTest::newRow("afterwards") << true;
    }
    void earlierPageArrivesLate()
    {
        QFETCH(bool, hasBegun);
        const QUrl other(u"http://site.example/a"_s);
        Setup setup;
        setup.request(m_other);
        setup.pages.cancel();
        setup.pages.setAttempts(m_site, other);
        if (hasBegun)
            setup.request(m_site);
        else
            QVERIFY(setup.pages.allows(QUrl(u"https://other.example/moved"_s), Source::Redirect));
        QVERIFY(!setup.pages.arrived(hasBegun ? m_other : QUrl(u"https://other.example/moved"_s)));
        QVERIFY(!setup.pages.isShown());

        setup.failAt(m_site, ERR_CONNECTION_REFUSED);
        QCOMPARE(setup.loaded, QList<QUrl>{m_site});
        setup.request(m_site);
        QVERIFY(setup.pages.allows(other, Source::Redirect));
        QVERIFY(!setup.pages.arrived(m_other));
        QVERIFY(setup.pages.isComing());
        QVERIFY(setup.pages.arrived(other));
        QVERIFY(!setup.pages.isComing());
    }

    void closedAddress()
    {
        const QUrl closed = OwnPages::closedAddress(m_site);
        QCOMPARE(closed.host(), QString());
        QCOMPARE(QUrl::fromEncoded(closed.toEncoded()), closed);
        // With the place in the page, for opening it elsewhere.
        QCOMPARE(OwnPages::closedSite(closed), std::optional(m_site));
        const QUrl nasty = QUrl::fromEncoded("https://site.example/a%2Fb?c=%26d&e=f%20g");
        QCOMPARE(OwnPages::closedSite(OwnPages::closedAddress(nasty)), std::optional(nasty));
        for (const char *other :
             {"https://site.example/", "wakaba:closed", "wakaba:closed?a",
              "wakaba:other?https%3A%2F%2Fsite.example%2F", "wakaba:closed?javascript%3Aalert(1)",
              "https:closed?https%3A%2F%2Fsite.example%2F"})
            QCOMPARE(OwnPages::closedSite(QUrl::fromEncoded(other)), std::nullopt);
    }

    // The lists of a profile don't let the site open. It isn't asked for, not even through what
    // it has stored; Wakaba's page is elsewhere.
    void eachPageHasAnAddress()
    {
        QSet<QUrl> addresses;
        for (const LocalPage page :
             {LocalPage::NotAnAddress, LocalPage::NoSuchPlace, LocalPage::NoAnswer,
              LocalPage::Damaged, LocalPage::NotSafe, LocalPage::Blocked, LocalPage::Stopped}) {
            const QUrl address = OwnPages::addressOf(page, m_site);
            QVERIFY(OwnPages::isOwnAddress(address));
            QVERIFY(!OwnPages::isForSites(address));
            QCOMPARE(OwnPages::siteOf(address), std::optional(m_site));
            QCOMPARE(OwnPages::addressToShow(address), m_site.toString());
            addresses << address;
            // Nobody else gets it, when there is nothing to say.
            const auto handler = Setup().pages.answers()->handlerFor(address);
            QVERIFY(handler);
            QVERIFY(!handler->GetResourceHandler(nullptr, nullptr, nullptr));
        }
        QCOMPARE(addresses.size(), 7);
        QCOMPARE(OwnPages::siteOf(OwnPages::notAnAddress()), std::nullopt);
        QCOMPARE(OwnPages::siteOf(m_site), std::nullopt);
    }

    void nobodySeesAnOwnAddress()
    {
        const QUrl closed = OwnPages::closedAddress(m_site);
        QCOMPARE(OwnPages::addressToShow(closed), m_site.toString());
        QCOMPARE(OwnPages::addressToShow(m_site), m_site.toString());
        QCOMPARE(OwnPages::addressToShow(OwnPages::notAnAddress()), QString());
        QCOMPARE(OwnPages::addressToShow({}), QString());
        QCOMPARE(OwnPages::titleToShow(closed.toString()), u"site.example"_s);
        QCOMPARE(OwnPages::titleToShow(QString::fromLatin1(closed.toEncoded())), u"site.example"_s);
        for (const QString &title : {u"Volcanoes"_s, u"site.example/a?b"_s, u"Wakaba: a word"_s,
                                     u"wakaba: a word"_s, u"https://site.example/"_s, QString()})
            QCOMPARE(OwnPages::titleToShow(title), title);
        // Also of those that there are none of.
        for (const QString &other :
             {u"wakaba:closed"_s, u"wakaba:closed?a"_s, u"wakaba:other?b"_s}) {
            QVERIFY(OwnPages::isOwnAddress(QUrl(other)));
            QCOMPARE(OwnPages::addressToShow(QUrl(other)), QString());
            QCOMPARE(OwnPages::titleToShow(other), QString());
        }
        QVERIFY(OwnPages::isOwnAddress(closed));
        QVERIFY(OwnPages::isOwnAddress(OwnPages::notAnAddress()));
        for (const QUrl &other : {m_site, QUrl()})
            QVERIFY(!OwnPages::isOwnAddress(other));
    }

    void refusedSite()
    {
        Setup setup;
        const auto sites = std::make_shared<SiteGate>();
        sites->setLists({.blocked = {u"site.example"_s}});
        setup.pages.setSites(sites);
        setup.pages.setAttempts(m_site, QUrl(u"http://site.example/a"_s));
        for (const Source source : {Source::Wakaba, Source::Page, Source::Redirect})
            QVERIFY(!setup.pages.allows(m_site, source));
        QCOMPARE(setup.refused, QList<QUrl>({m_site, m_site, m_site}));
        QCOMPARE(setup.loaded, QList<QUrl>());

        const QUrl closed = OwnPages::closedAddress(m_site);
        // Only Wakaba can send the view there.
        QVERIFY(!setup.pages.allows(closed, Source::Page));
        QVERIFY(!setup.pages.allows(closed, Source::Redirect));
        QVERIFY(setup.request(closed));
        setup.pages.arrived(closed);
        QVERIFY(setup.pages.isShown());
        QCOMPARE(setup.pages.refusal(), SiteAnswer::Blocked);

        QVERIFY(!setup.request(m_other));
        setup.pages.arrived(m_other);
        QVERIFY(!setup.pages.isShown());
        QCOMPARE(setup.pages.refusal(), SiteAnswer::Opens);
    }

    // Alloy can ask for an earlier page only after the newest one.
    void lateRequestDoesNotChangeTheRefusal()
    {
        Setup setup;
        const auto sites = std::make_shared<SiteGate>();
        sites->setLists({.blocked = {u"site.example"_s}});
        setup.pages.setSites(sites);
        const QUrl closed = OwnPages::closedAddress(m_site);
        QVERIFY(setup.pages.allows(m_other, Source::Wakaba));
        QVERIFY(setup.request(closed));
        QVERIFY(!setup.pages.answers()->handlerFor(m_other));
        setup.pages.arrived(closed);
        QCOMPARE(setup.pages.refusal(), SiteAnswer::Blocked);
    }

    // The page that opened this one has a hold on it, and can send it somewhere.
    void othersCantUseTheLinks()
    {
        Setup setup;
        const auto sites = std::make_shared<SiteGate>();
        sites->setLists({.blocked = {u"site.example"_s}});
        setup.pages.setSites(sites);
        setup.places = {{.name = u"Guest"_s}};
        const QUrl closed = OwnPages::closedAddress(m_site);
        setup.request(closed);
        setup.pages.arrived(closed);
        for (const char *address :
             {"https://go-back.invalid/", "https://go-back.invalid/?", "https://go-back.invalid/?1",
              "https://open-there.invalid/0", "https://open-there.invalid/0?",
              "https://open-there.invalid/0?1", "https://site.example/a?b",
              "https://other.example/"})
            QVERIFY(!setup.pages.allows(QUrl::fromEncoded(address), Source::Page));
        QCOMPARE(setup.wentBack, 0);
        QVERIFY(setup.chosen.isEmpty());
        QCOMPARE(setup.followed, QList<QUrl>());
        QCOMPARE(setup.refused, QList<QUrl>());

        // It can empty the window, but then nothing there is Wakaba's.
        setup.pages.arrived(QUrl(u"about:blank"_s));
        QVERIFY(!setup.pages.isShown());
        QCOMPARE(setup.pages.refusal(), SiteAnswer::Opens);
    }

    // The kid comes back to it when the site may be shown again.
    void closedPageLeadsToTheSiteAgain()
    {
        Setup setup;
        QVERIFY(!setup.pages.allows(OwnPages::closedAddress(m_site), Source::Wakaba));
        QCOMPARE(setup.followed, QList<QUrl>{m_site});
        QVERIFY(setup.pages.answers()->handlerFor(OwnPages::closedAddress(m_site)));
    }

    // Alloy's request for an earlier page can come after a newer one was asked for.
    void refusedSiteIsNeverAskedItself()
    {
        Setup setup;
        const auto sites = std::make_shared<SiteGate>();
        setup.pages.setSites(sites);
        QVERIFY(setup.pages.allows(m_site, Source::Wakaba));
        sites->setLists({.blocked = {u"site.example"_s}});
        QVERIFY(setup.pages.allows(m_other, Source::Wakaba));
        QVERIFY(!setup.pages.answers()->handlerFor(m_other));
        QVERIFY(setup.pages.answers()->handlerFor(m_site));
        QVERIFY(setup.pages.answers()->handlerFor(m_site));
    }

    void ownPageArrivesLate()
    {
        Setup setup;
        setup.failAt(m_other);
        QVERIFY(setup.request(setup.loaded.last()));
        setup.pages.cancel();
        setup.request(m_site);
        QVERIFY(!setup.pages.arrived(setup.loaded.last()));
        QVERIFY(setup.pages.isShown());
        QVERIFY(setup.pages.arrived(m_site));
        QVERIFY(!setup.pages.isShown());
    }

    // A place in the page makes no other page, and what the page goes to by itself is newer.
    void newestPage()
    {
        Setup setup;
        setup.request(m_site);
        QVERIFY(setup.pages.arrived(m_site.adjusted(QUrl::RemoveFragment)));
        QVERIFY(setup.pages.allows(m_other, Source::Page));
        QVERIFY(!setup.pages.arrived(m_site));
        QVERIFY(setup.pages.arrived(m_other));

        // It was a file, and no page will arrive for it.
        setup.request(m_site);
        setup.pages.ended();
        QVERIFY(setup.pages.arrived(m_other));
    }

    // Going back can bring a page without a request.
    void pageWithoutARequest()
    {
        Setup setup;
        setup.showProblem(m_site);
        setup.pages.cancel();
        setup.pages.arrived(m_other);
        QVERIFY(!setup.pages.isShown());
    }

    void closed()
    {
        Setup setup;
        setup.showProblem(m_site);
        const int before = setup.changes;
        setup.pages.reset();
        QVERIFY(!setup.pages.isShown());
        QCOMPARE(setup.changes, before + 1);
    }

    void onlyTheNextRequestIsAnswered()
    {
        const CefRefPtr<OwnPageAnswers> answers = new OwnPageAnswers;
        QVERIFY(!answers->handlerFor(m_site));
        answers->expect(u"x"_s);
        QVERIFY(answers->handlerFor(m_site));
        QVERIFY(!answers->handlerFor(m_site));
    }
};

QTEST_GUILESS_MAIN(TestOwnPages)
#include "tst_ownpages.moc"
