// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "windowfortests.h"

#include "alloyprofilebackend.h"
#include "browserwindows.h"
#include "profilepagepatience.h"
#include "profilesessions.h"
#include "profilewindowfortests.h"
#include "siteserver.h"
#include "windowtabs.h"

#include <QDeadlineTimer>
#include <QTemporaryDir>

#include <optional>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

const QString classroom = u"classroom.school.localhost"_s;
const QString accounts = u"accounts.school.localhost"_s;
const QString docs = u"docs.school.localhost"_s;
const QString games = u"games.localhost"_s;

const QString blockedWords = u"This site is on the list of blocked sites for"_s;
const QString notAllowedWords = u"This site is not on the list of allowed sites for"_s;

Password testPassword()
{
    QString text = u"site lists test password"_s;
    return Password::take(text);
}

SiteLists blocking(const QStringList &sites)
{
    return {.blocked = sites};
}
SiteLists allowing(const QStringList &sites)
{
    return {.allowed = sites};
}

} // namespace

// One profile in one window, with pages of several sites.
class TestSiteLists : public QObject
{
    Q_OBJECT

public:
    explicit TestSiteLists(Engine &engine) : m_engine(engine) { }

private:
    Engine &m_engine;
    SiteServer m_sites;
    QTemporaryDir m_folder;
    std::unique_ptr<BrowserWindows> m_windows;
    BrowserWindow *m_opened = nullptr;
    QUuid m_id;
    QSet<QUuid> m_waited;
    int m_sockets = 0;

    Window shown() const { return Window(m_opened->window()); }
    PageView *view() const { return m_opened->window()->property("view").value<PageView *>(); }
    WindowTabs *tabs() const { return m_opened->window()->property("tabs").value<WindowTabs *>(); }

    bool setLists(const SiteLists &lists)
    {
        auto settings = m_engine.profiles()->settings(m_id);
        if (!settings)
            return false;
        settings->sites = lists;
        return m_engine.profiles()->setSettings(m_id, *settings);
    }
    bool open(const QUrl &address) { return openAddress(m_opened->window(), address); }
    bool shows(const QString &site)
    {
        const bool is = waitFor(
                [&] {
                    return view() && view()->title() == site && !view()->isLoading()
                            && !view()->isOwnPage();
                },
                profilePagePatience(m_waited, m_id, patience));
        if (!is)
            report("page of " + site.toUtf8());
        return is;
    }
    bool visit(const QString &site) { return open(m_sites.address(site)) && shows(site); }

    QString text() const
    {
        return shown().source() ? sourceText(shown().source()->rows()) : QString();
    }
    // Wakaba's page is there instead, at the address of the site, and says this.
    bool refuses(const QString &site, const QString &words)
    {
        const bool is = waitFor([&] {
            return view() && view()->isOwnPage() && !view()->isLoading()
                    && QUrl(view()->shownAddress()).host() == site && text().contains(site)
                    && text().contains(words);
        });
        if (!is)
            report("refusal of " + site.toUtf8());
        else if (view()->title() != site)
            qWarning() << "The tab says" << view()->title() << "instead of" << site;
        return is && view()->title() == site;
    }
    void report(const QByteArray &waited) const
    {
        const PageView *page = view();
        qWarning() << "Waited for" << waited << "but" << (page ? page->title() : QString())
                   << (page ? page->shownAddress() : QString()) << "own"
                   << (page && page->isOwnPage()) << "loading" << (page && page->isLoading())
                   << "asked" << m_sites.asked << "text" << text().left(3000).right(900);
    }
    void follow(const QUrl &address, const QString &attributes = {})
    {
        run(view(),
            u"{ const a = document.createElement('a'); a.href = '%1'; %2;"
            "document.body.append(a); a.click() }"_s.arg(address.toString(), attributes));
    }
    // The page hears nothing before it has shown something.
    bool clickPage()
    {
        run(view(),
            u"addEventListener('click', () => { document.title = 'clicked' }, {once: true})"_s);
        return waitFor([&] {
            run(view(),
                u"if (performance.getEntriesByType('paint').length && document.title != 'clicked')"
                " document.title = 'drawn'"_s);
            if (view()->title() == u"drawn")
                shown().click(view());
            return view()->title() == u"clicked";
        });
    }
    // Whether a socket of the page gets as far as the server of this site. The page hears in
    // either case that it can't have one. Nothing when it doesn't.
    std::optional<bool> socketArrives(const QString &site)
    {
        SiteServer server;
        const QString answered = u"socket %1"_s.arg(++m_sockets);
        run(view(),
            u"new WebSocket('ws://%1/a').onerror = () => { document.title = '%2' }"_s.arg(
                    server.address(site, {}).authority(), answered));
        if (!waitFor([&] { return view()->title() == answered; }))
            return std::nullopt;
        return server.connections > 0;
    }
    void send(const QUrl &address, const QString &method)
    {
        run(view(),
            u"{ const f = document.createElement('form'); f.action = '%1'; f.method = '%2';"
            "document.body.append(f); f.submit() }"_s.arg(address.toString(), method));
    }

private slots:
    void initTestCase()
    {
        m_windows = std::make_unique<BrowserWindows>(&m_engine, m_folder.path());
        m_opened = m_windows->open();
        QVERIFY(m_opened);
        ProfileSessions &sessions = *m_windows->sessions();
        QSignalSpy created(&sessions, &ProfileSessions::createFinished);
        QObject::connect(&sessions, &ProfileSessions::createFinished, this,
                         [this](ProfileSessions::CreateResult, const QUuid &id) {
                             m_id = id;
                             m_opened->entries()->select(EntryKind::Profile, id);
                         });
        m_windows->holders()->expectNew(m_opened->entries()->window());
        QCOMPARE(sessions.create(u"School"_s, {}, testPassword()),
                 ProfileSessions::CreateResult::Created);
        QVERIFY(waitFor([&] { return created.size() == 1; }));
        Browser(m_opened->window()).resize({1440, 900});
        QVERIFY(QTest::qWaitForWindowExposed(m_opened->window()));
        QVERIFY(waitFor([&] { return view() != nullptr; }));
    }
    void cleanupTestCase()
    {
        m_windows->sessions()->lockAll(ProfileSession::LockReason::Closing);
        QVERIFY(waitFor([&] { return m_windows->sessions()->allLocked(); }, 4 * patience));
        m_windows.reset();
    }

    void init()
    {
        // A new tab has no history. The others go first: what is closed in them would open again.
        tabs()->add();
        const auto fresh = tabs()->activeTab();
        for (int row = tabs()->rowCount() - 1; row >= 0; --row) {
            const auto id =
                    tabs()->data(tabs()->index(row, 0), TabListModel::IdRole).value<TabId>();
            if (id != fresh)
                tabs()->requestClose(id);
        }
        QVERIFY(waitFor([&] { return tabs()->rowCount() == 1; }));
        QVERIFY(setLists({}));
        QVERIFY(visit(classroom));
        m_sites.asked.clear();
    }

    void everyWay_data()
    {
        QTest::addColumn<QString>("way");
        QTest::addColumn<bool>("allowlist");
        for (const char *way :
             {"address", "new tab", "link", "script", "replace", "redirect", "redirected link",
              "redirect of a redirect", "form", "sent form", "redirected form", "back", "forward",
              "popup", "popup on its own", "written popup", "file", "redirected file"}) {
            QTest::addRow("%s, blocked", way) << QString::fromLatin1(way) << false;
            QTest::addRow("%s, not allowed", way) << QString::fromLatin1(way) << true;
        }
    }
    void everyWay()
    {
        QFETCH(QString, way);
        QFETCH(bool, allowlist);
        const SiteLists lists = allowlist ? allowing({u"school.localhost"_s}) : blocking({games});
        const QUrl target = m_sites.address(games);
        const QUrl moved = m_sites.redirect(classroom, target);
        if (way == u"back" || way == u"forward")
            QVERIFY(visit(games));
        if (way == u"back")
            QVERIFY(visit(classroom));
        if (way == u"forward") {
            view()->goBack();
            QVERIFY(shows(classroom));
        }
        m_sites.asked.clear();
        QVERIFY(setLists(lists));
        const int count = tabs()->rowCount();

        if (way == u"address") {
            QVERIFY(open(target));
        } else if (way == u"new tab") {
            tabs()->add();
            QVERIFY(open(target));
        } else if (way == u"link") {
            follow(target);
        } else if (way == u"script") {
            run(view(), u"location.href = '%1'"_s.arg(target.toString()));
        } else if (way == u"replace") {
            run(view(), u"location.replace('%1')"_s.arg(target.toString()));
        } else if (way == u"redirect") {
            QVERIFY(open(moved));
        } else if (way == u"redirected link") {
            follow(moved);
        } else if (way == u"redirect of a redirect") {
            QVERIFY(open(m_sites.redirect(accounts, moved)));
        } else if (way == u"form") {
            send(target, u"get"_s);
        } else if (way == u"sent form") {
            send(target, u"post"_s);
        } else if (way == u"redirected form") {
            send(moved, u"post"_s);
        } else if (way == u"back") {
            view()->goBack();
        } else if (way == u"forward") {
            view()->goForward();
        } else if (way == u"file") {
            follow(m_sites.address(games, u"/file"_s), u"a.download = ''"_s);
        } else if (way == u"redirected file") {
            follow(m_sites.redirect(classroom, m_sites.address(games, u"/file"_s)),
                   u"a.download = ''"_s);
        } else {
            // One click allows one popup.
            QVERIFY(clickPage());
            const QString script = way == u"written popup"
                    ? u"{ const w = window.open(); w.location = '%1' }"_s
                    : way == u"popup" ? u"window.open('%1')"_s
                                      : u"window.open('%1', '', 'noopener')"_s;
            run(view(), script.arg(target.toString()));
            QVERIFY(waitFor([&] { return tabs()->rowCount() == count + 1; }));
        }

        QVERIFY(refuses(games, allowlist ? notAllowedWords : blockedWords));
        // The site knows nothing of it. Only a redirected file is found out when it comes, unless
        // nothing at all may come from there.
        if (way != u"redirected file" || !allowlist)
            QCOMPARE(m_sites.askedAt(games), QStringList());
        QCOMPARE(view()->pendingAddress(), QString());
        QVERIFY(m_windows->sessions()->session(m_id)->state() == ProfileSession::State::Unlocked);
    }

    void goingBack_data()
    {
        QTest::addColumn<QString>("way");
        QTest::addColumn<bool>("exists");
        QTest::newRow("after a link") << u"link"_s << true;
        QTest::newRow("after a redirect") << u"redirect"_s << true;
        QTest::newRow("in a new tab") << u"new tab"_s << false;
        QTest::newRow("reloaded in a new tab") << u"reload"_s << false;
    }
    void goingBack()
    {
        QFETCH(QString, way);
        QFETCH(bool, exists);
        QVERIFY(setLists(blocking({games})));
        const QUrl target = m_sites.address(games);
        if (way == u"link" || way == u"redirect") {
            follow(way == u"link" ? target : m_sites.redirect(classroom, target));
        } else {
            tabs()->add();
            QVERIFY(open(target));
        }
        QVERIFY(refuses(games, blockedWords));
        if (way == u"reload") {
            QSignalSpy arrived(view(), &PageView::arrived);
            view()->reload();
            QVERIFY(waitFor([&] { return arrived.size() == 1; }));
            QVERIFY(refuses(games, blockedWords));
        }
        QCOMPARE(text().contains(u"Go back"_s), exists);
        QCOMPARE(view()->canGoBack(), exists);
        if (exists) {
            run(view(), u"document.querySelector('.back').click()"_s);
            QVERIFY(shows(classroom));
            QVERIFY(view()->canGoForward());
        }
        QCOMPARE(m_sites.askedAt(games), QStringList());
    }

    // The example of the plan, with other names.
    void school()
    {
        QVERIFY(setLists(allowing({classroom, accounts})));
        // To the sign-in and back.
        follow(m_sites.address(accounts));
        QVERIFY(shows(accounts));
        follow(m_sites.redirect(accounts, m_sites.address(classroom)));
        QVERIFY(shows(classroom));
        for (const QString &site : {u"school.localhost"_s, docs, games}) {
            QVERIFY(open(m_sites.address(site)));
            QVERIFY(refuses(site, notAllowedWords));
            QCOMPARE(m_sites.askedAt(site), QStringList());
        }
        // What an allowed page has from elsewhere.
        QVERIFY(visit(classroom));
        run(view(),
            u"{ const f = document.createElement('iframe'); f.src = '%1';"
            "document.body.append(f) }"_s.arg(m_sites.address(games).toString()));
        QVERIFY(waitFor([&] { return !m_sites.askedAt(games).isEmpty(); }));
        QVERIFY(shows(classroom));
        // Wakaba's own pages are about no site.
        view()->showNotAnAddress();
        QVERIFY(waitFor([&] { return text().contains(u"That is not an address"_s); }));
    }

    void openPagesChangeAtOnce()
    {
        QVERIFY(visit(games));
        const auto gamesTab = tabs()->activeTab();
        tabs()->add();
        QVERIFY(visit(classroom));
        run(view(), u"window.kept = 'lava'"_s);
        PageView *const page = view();
        QSignalSpy arrived(page, &PageView::arrived);
        m_sites.asked.clear();

        QVERIFY(setLists(allowing({classroom})));
        tabs()->choose(gamesTab);
        QVERIFY(refuses(games, notAllowedWords));
        // Another reason for the same page.
        QVERIFY(setLists(blocking({games})));
        QVERIFY(refuses(games, blockedWords));
        QCOMPARE(m_sites.asked, QStringList());
        QCOMPARE(arrived.size(), 0);

        QVERIFY(setLists({}));
        QVERIFY(shows(games));
        QCOMPARE(arrived.size(), 0);
        // Wakaba's pages before it are not worth going back to.
        QSignalSpy came(view(), &PageView::arrived);
        view()->goBack();
        QVERIFY(waitFor([&] { return came.size() == 1; }));
        QVERIFY(shows(games));
        view()->goBack();
        QVERIFY(shows(classroom));
    }

    // Back from Wakaba's page goes past what doesn't open.
    void backPastRefusedPages()
    {
        QVERIFY(visit(docs));
        QVERIFY(visit(games));
        QVERIFY(open(m_sites.address(games, u"/page?2"_s)));
        QVERIFY(waitFor([&] { return view()->shownAddress().endsWith(u"?2"); }));
        QVERIFY(setLists(blocking({games})));
        QVERIFY(refuses(games, blockedWords));
        QVERIFY(text().contains(u"Go back"_s));
        view()->goBack();
        QVERIFY(shows(docs));
        view()->goForward();
        QVERIFY(refuses(games, blockedWords));
        run(view(), u"document.querySelector('a').click()"_s);
        QVERIFY(shows(docs));
    }

    // Wakaba's page is in the history like any other, and nothing shows its address.
    void refusedPageIsInTheHistory_data()
    {
        QTest::addColumn<QString>("way");
        for (const char *way : {"address", "link", "redirect", "script"})
            QTest::newRow(way) << QString::fromLatin1(way);
    }
    void refusedPageIsInTheHistory()
    {
        QFETCH(QString, way);
        QVERIFY(setLists(blocking({games})));
        QVERIFY(visit(docs));
        const QUrl target = m_sites.address(games);
        QStringList seen;
        // Ends with this row.
        QObject listener;
        const auto note = [&, page = view()] {
            seen << page->title() << page->shownAddress() << page->pendingAddress();
        };
        connect(view(), &PageView::titleChanged, &listener, note);
        connect(view(), &PageView::shownAddressChanged, &listener, note);
        connect(view(), &PageView::pendingAddressChanged, &listener, note);
        if (way == u"address")
            QVERIFY(open(target));
        else if (way == u"link")
            follow(target);
        else if (way == u"redirect")
            QVERIFY(open(m_sites.redirect(classroom, target)));
        else
            run(view(), u"location.href = '%1'"_s.arg(target.toString()));
        QVERIFY(refuses(games, blockedWords));
        const auto reload = [&] {
            QSignalSpy arrived(view(), &PageView::arrived);
            view()->reload();
            return waitFor([&] { return arrived.size() > 0; }) && refuses(games, blockedWords);
        };
        for (int round = 0; round < 2; ++round) {
            view()->goBack();
            QVERIFY(shows(docs));
            view()->goForward();
            QVERIFY(refuses(games, blockedWords));
            QVERIFY(reload());
            QVERIFY(view()->canGoBack());
        }
        // From further away, and with the page's own link.
        QVERIFY(visit(classroom));
        run(view(), u"history.back()"_s);
        QVERIFY(refuses(games, blockedWords));
        run(view(), u"document.querySelector('.back').click()"_s);
        QVERIFY(shows(docs));
        run(view(), u"history.forward()"_s);
        QVERIFY(refuses(games, blockedWords));
        view()->goForward();
        QVERIFY(shows(classroom));
        // When its process ends, it can be made again. Back skips it, Forward doesn't.
        view()->goBack();
        QVERIFY(shows(docs));
        view()->goForward();
        QVERIFY(refuses(games, blockedWords));
        view()->transport()->send(R"({"id": 1000000, "method": "Page.crash"})");
        QVERIFY(waitFor([&] { return view()->isStopped(); }));
        QVERIFY(reload());
        QCOMPARE(m_sites.askedAt(games), QStringList());
        QCOMPARE(seen.filter(u"wakaba:"_s), QStringList());
    }

    // Back is Wakaba's, also when it skips something.
    void backIsNotForThePageToChange()
    {
        QVERIFY(setLists(blocking({games})));
        QVERIFY(visit(docs));
        QVERIFY(open(m_sites.address(games)));
        QVERIFY(refuses(games, blockedWords));
        QVERIFY(visit(classroom));
        run(view(),
            u"history.go = History.prototype.go = history.back = () => { document.title = 'no' };"
            "document.title = 'changed'"_s);
        QVERIFY(waitFor([&] { return view()->title() == u"changed"; }));
        view()->goBack();
        QVERIFY(shows(docs));
        QVERIFY(view()->canGoForward());
    }

    // The page may ask first, as when it is left.
    void unsavedInputIsNotLost()
    {
        QVERIFY(visit(games));
        QVERIFY(clickPage());
        run(view(), u"onbeforeunload = event => event.preventDefault(); document.title = 'asks'"_s);
        QVERIFY(waitFor([&] { return view()->title() == u"asks"; }));
        QVERIFY(setLists(blocking({games})));
        QVERIFY(waitFor([&] { return view()->dialogs()->kind() == PageDialogs::Kind::Leave; }));
        QVERIFY(shown().press(u"Stay here"_s));
        QTest::qWait(500);
        QCOMPARE(view()->title(), u"asks"_s);
        QCOMPARE(view()->dialogs()->kind(), PageDialogs::Kind::None);
        // From here on it goes nowhere at that site.
        follow(m_sites.address(games));
        QVERIFY(waitFor([&] { return view()->dialogs()->kind() == PageDialogs::Kind::Leave; }));
        QVERIFY(shown().press(u"Leave"_s));
        QVERIFY(refuses(games, blockedWords));
    }

    // It was on its way when the list changed.
    void lateArrival()
    {
        QVERIFY(open(m_sites.address(games)));
        QVERIFY(setLists(blocking({games})));
        QVERIFY(refuses(games, blockedWords));
        QTest::qWait(300);
        QVERIFY(refuses(games, blockedWords));
    }

    void listsThatCantBeRead()
    {
        QVERIFY(setLists({.unreadable = u"from a later version"_s}));
        const QString words = u"Wakaba can't read the lists of sites for"_s;
        QVERIFY(refuses(classroom, words));
        QVERIFY(open(m_sites.address(docs)));
        QVERIFY(refuses(docs, words));
        QCOMPARE(m_sites.asked, QStringList());
        QVERIFY(setLists({}));
        QVERIFY(shows(docs));
    }

    // A site that was visited before can answer without the network.
    void storedAnswersDontCount_data()
    {
        QTest::addColumn<QString>("way");
        for (const char *way : {"address", "link", "reload", "back", "at once"})
            QTest::newRow(way) << QString::fromLatin1(way);
    }
    void storedAnswersDontCount()
    {
        QFETCH(QString, way);
        const QString stores = u"%1.stores.localhost"_s.arg(QString(way).remove(u' '));
        QVERIFY(visit(stores));
        run(view(),
            u"navigator.serviceWorker.register('/worker.js').then(() => "
            "navigator.serviceWorker.ready).then(() => document.title = 'registered')"_s);
        QVERIFY(waitFor([&] { return view()->title() == u"registered"; }));
        // That it does is what this is about.
        QVERIFY(open(m_sites.address(stores)));
        QVERIFY(shows(u"stored"_s));

        const bool isLeft = way == u"address" || way == u"link" || way == u"back";
        if (isLeft)
            QVERIFY(visit(classroom));
        m_sites.asked.clear();
        QVERIFY(setLists(blocking({u"stores.localhost"_s})));
        if (way == u"address")
            QVERIFY(open(m_sites.address(stores)));
        else if (way == u"link")
            follow(m_sites.address(stores));
        else if (way == u"back")
            view()->goBack();
        else if (way == u"reload")
            view()->reload();
        QVERIFY(refuses(stores, blockedWords));
        QTest::qWait(300);
        QVERIFY(refuses(stores, blockedWords));
        QCOMPARE(m_sites.asked, QStringList());
    }

    // Wakaba's page can name the other profiles, so nobody else may read or use it.
    void theOpenerHasNoPowerOverThePage()
    {
        QVERIFY(setLists(blocking({games})));
        QVERIFY(clickPage());
        PageView *const opener = view();
        run(view(), u"window.other = window.open('%1')"_s.arg(m_sites.address(games).toString()));
        QVERIFY(waitFor([&] { return view() != opener; }));
        QVERIFY(refuses(games, blockedWords));
        PageView *const page = view();
        QSignalSpy arrived(page, &PageView::arrived);

        run(opener,
            u"{ let read = 'nothing'; try { read = other.document.body.innerText } catch {}"
            "document.title = 'read ' + read }"_s);
        QVERIFY(waitFor([&] { return opener->title().startsWith(u"read"_s); }));
        QCOMPARE(opener->title(), u"read nothing"_s);
        for (const QString &address :
             {u"https://go-back.invalid/"_s, u"https://go-back.invalid/?1"_s,
              view()->property("shownAddress").toString(), m_sites.address(classroom).toString(),
              u"javascript:document.title='x'"_s})
            run(opener, u"try { other.location = \"%1\" } catch {}"_s.arg(address));
        QTest::qWait(700);
        QCOMPARE(arrived.size(), 0);
        QVERIFY(refuses(games, blockedWords));
        QCOMPARE(m_sites.askedAt(games), QStringList());

        // It can empty the window. That isn't Wakaba's page any more.
        run(opener, u"other.location = 'about:blank'"_s);
        QVERIFY(waitFor([&] { return arrived.size() > 0; }));
        QVERIFY(!page->isOwnPage());
        QVERIFY(waitFor([&] { return !text().contains(blockedWords); }));
    }

    // Row 7: nothing comes from a blocked site, however a page asks for it. Alloy doesn't do more
    // than this: it asks for no icons, manifests, pings or beacons, and opens nothing ahead.
    void everyPart_data()
    {
        QTest::addColumn<QString>("script");
        const auto row = [](const char *name, const char *script) {
            QTest::newRow(name) << QString::fromLatin1(script);
        };
        // HTTP is the blocked site, WS the same as a socket, OWN the site of the page.
        const auto element = [&](const char *name, const QByteArray &html) {
            row(name, "document.body.insertAdjacentHTML('beforeend', `" + html + "`)");
        };
        element("picture", "<img src='HTTP/a.png'>");
        element("picture set", "<img srcset='HTTP/a.png 1x'>");
        element("picture in a drawing", "<svg><image href='HTTP/a.png'/></svg>");
        element("background", "<p style='background:url(HTTP/a.png)'>x</p>");
        element("cursor", "<style>body{cursor:url(HTTP/a.png),auto}</style>");
        element("style sheet", "<link rel=stylesheet href='HTTP/a.css'>");
        element("imported style sheet", "<style>@import url(HTTP/a.css);</style>");
        element("font",
                "<style>@font-face{font-family:f;src:url(HTTP/a.ttf)}</style>"
                "<p style='font-family:f'>x</p>");
        element("video", "<video src='HTTP/a.mp4' autoplay muted></video>");
        element("video poster", "<video poster='HTTP/a.png'></video>");
        element("sound", "<audio src='HTTP/a.mp3' preload=auto></audio>");
        element("subtitles", "<video crossorigin src='x'><track default src='HTTP/a.vtt'></video>");
        element("frame", "<iframe src='HTTP/page'></iframe>");
        element("frame in a sandbox", "<iframe sandbox src='HTTP/page'></iframe>");
        element("object", "<object data='HTTP/page'></object>");
        element("embedded", "<embed src='HTTP/a.svg' type='image/svg+xml'>");
        element("picture in a written frame",
                "<iframe srcdoc=\"<img src='HTTP/a.png'>\"></iframe>");
        element("frame that moves on", "<iframe src='OWN/to?HTTP/page'></iframe>");
        element("preload", "<link rel=preload as=image href='HTTP/a.png'>");
        element("prefetch", "<link rel=prefetch href='HTTP/a.png'>");
        element("module preload", "<link rel=modulepreload href='HTTP/a.js'>");
        element("redirected picture", "<img src='OWN/to?HTTP/a.png'>");
        element("twice redirected picture", "<img src='OWN/to?OWN/to?HTTP/a.png'>");
        const auto script = [&](const char *name, const QByteArray &attributes) {
            row(name,
                "document.body.append(Object.assign(document.createElement('script'), " + attributes
                        + "))");
        };
        script("script", "{src: 'HTTP/a.js'}");
        script("module", "{type: 'module', src: 'HTTP/a.js'}");
        script("imported module", "{type: 'module', textContent: 'import \"HTTP/a.js\"'}");
        row("import()", "import('HTTP/a.js')");
        row("fetch", "fetch('HTTP/a')");
        row("fetch that lasts", "fetch('HTTP/a', {keepalive: true, mode: 'no-cors'})");
        row("redirected fetch", "fetch('OWN/to?HTTP/a', {mode: 'no-cors'})");
        row("request", "{ const r = new XMLHttpRequest; r.open('GET', 'HTTP/a'); r.send() }");
        row("event stream", "new EventSource('HTTP/a')");
        row("socket", "new WebSocket('WS/a')");
        row("sent form in a frame",
            "document.body.insertAdjacentHTML('beforeend', `<iframe name=f></iframe>"
            "<form id=g target=f method=post action='HTTP/a'></form>`); g.submit()");
        const auto worker = [&](const char *name, const QByteArray &make, const QByteArray &code) {
            row(name, make + "('/script?" + code.toPercentEncoding("()/:'") + "')");
        };
        worker("worker", "new Worker", "fetch(\"HTTP/a\",{mode:\"no-cors\"})");
        worker("worker's import", "new Worker", "importScripts(\"HTTP/a.js\")");
        worker("worker's socket", "new Worker", "new WebSocket(\"WS/a\")");
        worker("worker's redirect", "new Worker", "fetch(\"/to?HTTP/a\",{mode:\"no-cors\"})");
        worker("shared worker", "new SharedWorker", "fetch(\"HTTP/a\",{mode:\"no-cors\"})");
        worker("shared worker's socket", "new SharedWorker", "new WebSocket(\"WS/a\")");
        worker("service worker", "navigator.serviceWorker.register",
               "/*ROUND*/fetch(\"HTTP/a\",{mode:\"no-cors\"})");
        worker("service worker's import", "navigator.serviceWorker.register",
               "/*ROUND*/importScripts(\"HTTP/a.js\")");
        worker("service worker's socket", "navigator.serviceWorker.register",
               "/*ROUND*/new WebSocket(\"WS/a\")");
        worker("service worker's redirect", "navigator.serviceWorker.register",
               "/*ROUND*/fetch(\"/to?HTTP/a\",{mode:\"no-cors\"})");
        row("report", "location.href = 'OWN/reporting?HTTP/a'");
        row("header ahead", "location.href = 'OWN/hinting?HTTP/a.png'");
        row("call",
            "{ const c = new RTCPeerConnection({iceServers: [{urls: "
            "'turn:HOST?transport=tcp', username: 'a', credential: 'a'}]});"
            "c.createDataChannel('x'); c.createOffer().then(o => c.setLocalDescription(o)) }");
    }
    void everyPart()
    {
        QFETCH(QString, script);
        SiteServer closed;
        const auto tryIt = [&](const QString &round, int time) {
            const QUrl there = closed.address(games, {});
            QString code = script;
            code.replace(u"HTTP"_s, there.toString())
                    .replace(u"WS"_s, u"ws://"_s + there.authority())
                    .replace(u"HOST"_s, there.authority())
                    .replace(u"OWN"_s, m_sites.address(classroom, {}).toString())
                    .replace(u"ROUND"_s, round);
            closed.connections = 0;
            run(view(), code);
            return waitFor([&] { return closed.connections > 0; }, time);
        };
        // That it leads there at all is worth knowing.
        QVERIFY2(tryIt(u"first"_s, patience), "This way leads nowhere");
        QVERIFY(setLists(blocking({games})));
        // Shared workers end with their pages.
        QVERIFY(visit(docs));
        QVERIFY(visit(classroom));
        QVERIFY(!tryIt(u"second"_s, 1500));
        QCOMPARE(closed.connections, 0);
    }

    // Where a rule is needed below another one.
    void socketsKeepToExceptions_data()
    {
        QTest::addColumn<SiteLists>("lists");
        QTest::addColumn<QString>("site");
        QTest::addColumn<bool>("opens");
        // Another one that is refused, and for the same reason as the site if that is, too.
        QTest::addColumn<QString>("refused");
        const QString good = u"good."_s + games;
        const QString bad = u"bad."_s + good;
        const QString aside = u"aside."_s + games;
        const SiteLists both{.blocked = {games, bad}, .allowed = {good, classroom}};
        QTest::newRow("blocked") << both << games << false << aside;
        QTest::newRow("below it") << both << u"other."_s + games << false << aside;
        QTest::newRow("allowed below it") << both << good << true << aside;
        QTest::newRow("below that") << both << u"more."_s + good << true << aside;
        QTest::newRow("blocked below that") << both << bad << false << aside;
        QTest::newRow("deep below a blocked name")
                << blocking({bad}) << u"a.b."_s + bad << false << u"c.d."_s + bad;
    }
    void socketsKeepToExceptions()
    {
        QFETCH(SiteLists, lists);
        QFETCH(QString, site);
        QFETCH(bool, opens);
        QFETCH(QString, refused);
        QCOMPARE(socketArrives(refused), std::optional(true));
        QVERIFY(setLists(lists));
        // Alloy takes a moment for its filters.
        const QDeadlineTimer end(patience);
        std::optional<bool> arrives = true;
        while (arrives == true && !end.hasExpired())
            arrives = socketArrives(refused);
        QCOMPARE(arrives, std::optional(false));
        QCOMPARE(socketArrives(site), std::optional(opens));
    }

    // Row 6 of the plan: the list of allowed sites is only about pages.
    void allowedSitesKeepTheirParts()
    {
        QVERIFY(setLists(allowing({classroom})));
        SiteServer other;
        run(view(),
            u"new Image().src = '%1'; new WebSocket('ws://%2/a')"_s.arg(
                    other.address(games, u"/a.png"_s).toString(),
                    other.address(games, {}).authority()));
        QVERIFY(waitFor([&] { return other.connections == 2; }));
    }

    void listsHoldAfterUnlocking()
    {
        QVERIFY(setLists({.blocked = {games}, .allowed = {classroom}}));
        ProfileSessions &sessions = *m_windows->sessions();
        sessions.lockAll(ProfileSession::LockReason::Closing);
        QVERIFY(waitFor([&] { return sessions.allLocked(); }, 4 * patience));
        QVERIFY(sessions.session(m_id)->unlock(testPassword()));
        m_windows->holders()->expect(m_opened->entries()->window(), m_id);
        QVERIFY(waitFor([&] { return m_engine.profiles()->context(m_id) && view(); },
                        4 * patience));
        m_opened->entries()->select(EntryKind::Profile, m_id);
        QVERIFY(open(m_sites.address(docs)));
        QVERIFY(refuses(docs, notAllowedWords));
        QVERIFY(open(m_sites.address(games)));
        QVERIFY(refuses(games, blockedWords));
        QVERIFY(visit(classroom));
        SiteServer closed;
        run(view(),
            u"new Image().src = '%1'; new WebSocket('ws://%2/a')"_s.arg(
                    closed.address(games, u"/a.png"_s).toString(),
                    closed.address(games, {}).authority()));
        QVERIFY(!waitFor([&] { return closed.connections > 0; }, 1500));
    }

    // What the page offers is the list of the page menu, and leads the same way.
    void openInAnotherPlace()
    {
        const QUuid school = m_id;
        ProfileSessions &sessions = *m_windows->sessions();
        QSignalSpy created(&sessions, &ProfileSessions::createFinished);
        m_windows->holders()->expectNew(m_opened->entries()->window());
        QCOMPARE(sessions.create(u"Home"_s, {}, testPassword()),
                 ProfileSessions::CreateResult::Created);
        QVERIFY(waitFor([&] { return created.size() == 1; }, 4 * patience));
        const QUuid home = std::exchange(m_id, school);
        QVERIFY(sessions.session(home)->lock(ProfileSession::LockReason::Closing));
        QVERIFY(waitFor(
                [&] { return sessions.session(home)->state() == ProfileSession::State::Locked; },
                4 * patience));
        const auto choose = [&](const QString &name) {
            run(view(),
                u"[...document.querySelectorAll('nav a')].find("
                "a => a.querySelector('span').innerText === '%1').click()"_s.arg(name));
        };
        const auto comeBack = [&] {
            m_opened->entries()->select(EntryKind::Profile, school);
            return refuses(games, notAllowedWords);
        };

        m_opened->entries()->select(EntryKind::Profile, school);
        QVERIFY(waitFor([&] { return view() != nullptr; }));
        QVERIFY(setLists(allowing({classroom})));
        QUrl target = m_sites.address(games);
        target.setFragment(u"here"_s);
        QVERIFY(open(target));
        QVERIFY(refuses(games, notAllowedWords));
        run(view(),
            u"document.title = [...document.querySelectorAll('nav a')].map(a => a.innerText"
            ".trim().replace(/\\s+/g, ' ') + (a.querySelector('img')?.naturalWidth)).join()"_s);
        QVERIFY(waitFor([&] { return view()->title().contains(u','); }));
        QCOMPARE(view()->title(), u"No profile84,Guest84,Home Locked84"_s);
        run(view(), u"document.title = '%1'"_s.arg(games));
        QVERIFY(text().contains(u"School"_s));

        for (const QString &name : {u"No profile"_s, u"Guest"_s}) {
            choose(name);
            QVERIFY(waitFor([&] { return m_opened->entries()->profile().isNull(); }));
            QVERIFY(waitFor(
                    [&] { return view() && view()->title() == games && !view()->isOwnPage(); },
                    4 * patience));
            QCOMPARE(QUrl(view()->shownAddress()), target);
            QVERIFY(comeBack());
        }

        // A locked one is unlocked first, and nothing is asked for until then.
        m_sites.asked.clear();
        choose(u"Home"_s);
        QVERIFY(waitFor([&] { return m_opened->entries()->profile() == home; }));
        QVERIFY(waitFor([&] { return passwordInputs(m_opened->window()).size() == 1; }));
        QVERIFY(m_opened->entries()->isLinkWaiting());
        // The page in Guest can still ask for its icon.
        QVERIFY(!m_sites.asked.contains(games + u"/page"_s));
        QVERIFY(submitUnlock(m_opened->window(), u"site lists test password"_s));
        QVERIFY(waitFor([&] { return view() && view()->title() == games && !view()->isOwnPage(); },
                        4 * patience));
        QCOMPARE(QUrl(view()->shownAddress()), target);

        // The page may be older than a change. Then nothing opens, and the page is made again.
        QVERIFY(comeBack());
        QCOMPARE(sessions.registry().setHandle(home, u"Casa"_s), RegistryResult::Done);
        choose(u"Home"_s);
        QVERIFY(waitFor([&] { return text().contains(u"Casa"_s); }));
        QCOMPARE(m_opened->entries()->profile(), school);
    }

    // Guest and No profile have none.
    void otherWindowsAreFree()
    {
        QVERIFY(setLists(allowing({classroom})));
        for (const EntryKind kind : {EntryKind::NoProfile, EntryKind::Guest}) {
            BrowserWindow *other = m_windows->open(kind, {}, m_sites.address(games));
            QVERIFY(other);
            QVERIFY(waitFor([&] {
                const auto *page = other->window()->property("view").value<PageView *>();
                return page && page->title() == games && !page->isOwnPage();
            }));
            const QPointer<QQuickWindow> window = other->window();
            window->close();
            QVERIFY(waitFor([&] { return window.isNull(); }));
        }
    }

    // Row 12 of the plan: a site that didn't open was not visited.
    void refusedSitesLeaveNoRecord()
    {
        const QString never = u"never.localhost"_s;
        QVERIFY(setLists(blocking({never})));
        QVERIFY(open(m_sites.address(never)));
        QVERIFY(refuses(never, blockedWords));
        view()->reload();
        QVERIFY(refuses(never, blockedWords));
        QVERIFY(visit(classroom));
        follow(m_sites.redirect(classroom, m_sites.address(never)));
        QVERIFY(refuses(never, blockedWords));
        QTest::qWait(1000);

        std::optional<QList<SiteRecord>> records;
        bool listed = false;
        m_engine.profiles()->list(m_id, [&](const auto &found) {
            records = found;
            listed = true;
        });
        QVERIFY(waitFor([&] { return listed; }));
        QVERIFY(records);
        QStringList sites;
        for (const SiteRecord &record : *records)
            sites << record.site;
        QVERIFY2(sites.contains(u"school.localhost"_s), qPrintable(sites.join(u' ')));
        QVERIFY2(!sites.contains(never), qPrintable(sites.join(u' ')));
        QVERIFY2(sites.filter(u"closed"_s).isEmpty(), qPrintable(sites.join(u' ')));
    }
};

WAKABA_BROWSER_TEST_MAIN(TestSiteLists)
#include "tst_sitelists.moc"
