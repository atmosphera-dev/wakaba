// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// Closing a window or a tab, quitting and locking while the page is on its way somewhere.
// All of it with the real windows and an encrypted profile.

#include "alloyprofilebackend.h"
#include "browserwindows.h"
#include "profilepagepatience.h"
#include "profilescontroller.h"
#include "profilesessions.h"
#include "windowfortests.h"
#include "windowtabs.h"

#include <QDir>
#include <QFile>
#include <QPointer>
#include <QScopeGuard>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>

using namespace wakaba;
using namespace Qt::StringLiterals;
using Kind = PageDialogs::Kind;

namespace {

// Holds an answer back without holding up the test.
class HoldingServer : public QTcpServer
{
public:
    HoldingServer()
    {
        if (!listen(QHostAddress::LocalHost))
            qFatal("The server can't listen");
        connect(this, &QTcpServer::newConnection, this, [this] { acceptConnections(); });
    }

    QUrl address(const QString &path, bool asks = false, bool slow = false) const
    {
        return QUrl(u"http://127.0.0.1:%1/%2?asks=%3&slow=%4"_s.arg(serverPort())
                            .arg(path)
                            .arg(asks)
                            .arg(slow));
    }

    void holdNextPage(bool holds = true) { m_holdsPages = holds; }
    bool isHolding() const { return m_holding; }
    int requests() const { return m_requests; }
    // Called when this page is asked for, before the answer or right after it.
    void setHook(const QString &path, bool afterwards, std::function<void()> hook)
    {
        m_hookPath = path;
        m_hookAfterwards = afterwards;
        m_hook = std::move(hook);
    }

private:
    void acceptConnections()
    {
        while (auto *socket = nextPendingConnection()) {
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] { answer(socket); });
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        }
    }

    void answer(QTcpSocket *socket)
    {
        if (!socket->peek(socket->bytesAvailable()).contains("\r\n\r\n"))
            return;
        const QUrl target = QUrl::fromEncoded(socket->readAll().split(' ').value(1));
        // Alloy asks for the icon whenever it likes. That is no page on its way.
        if (target.path() == u"/favicon.ico") {
            socket->write("HTTP/1.1 404 Not Found\r\nConnection: close\r\n"
                          "Content-Length: 0\r\n\r\n");
            socket->disconnectFromHost();
            return;
        }
        ++m_requests;
        const auto hook = target.path() == u'/' + m_hookPath ? std::exchange(m_hook, nullptr)
                                                             : std::function<void()>();
        if (hook && !m_hookAfterwards)
            hook();
        if (target.path() == u"/held" || m_holdsPages) {
            m_holding = true;
            return;
        }
        QByteArray body = "<!doctype html><title>Ready</title>"
                          "<input id='work'><script>";
        if (target.query().contains(u"asks=1"))
            body += "onbeforeunload = event => event.preventDefault();";
        // Never there for long. It would ask, but nobody has used it.
        if (target.path() == u"/moving") {
            body += "onbeforeunload = event => event.preventDefault();"
                    "setTimeout(() => location.replace('/moving?' + Math.random()), 1);";
        }
        body += "</script>";
        if (target.query().contains(u"slow=1"))
            body += "<img src='/held'>";
        socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n"
                      "Cache-Control: no-store\r\nConnection: close\r\nContent-Length: "
                      + QByteArray::number(body.size()) + "\r\n\r\n" + body);
        socket->disconnectFromHost();
        if (hook && m_hookAfterwards) {
            socket->flush();
            hook();
        }
    }

    bool m_holdsPages = false;
    bool m_holding = false;
    int m_requests = 0;
    QString m_hookPath;
    bool m_hookAfterwards = false;
    std::function<void()> m_hook;
};

// Opening and locking a profile wait for the disk.
constexpr int endingPatience = 60000;

const QStringList actions{u"window"_s, u"tab"_s, u"quit"_s, u"close"_s};

// The window of the profile in this folder, with one page in it.
struct Fixture
{
    Fixture(Engine &engine, const QString &folder) : windows(&engine, folder) { }
    ~Fixture()
    {
        // The next one unlocks the same profile.
        windows.sessions()->lockAll(ProfileSession::LockReason::Closing);
        if (!waitFor([&] { return windows.sessions()->allLocked(); }, endingPatience))
            qWarning("The profile is not locked yet");
    }

    bool open()
    {
        QString text = u"closing navigation test"_s;
        Password password = Password::take(text);
        ProfileSessions &sessions = *windows.sessions();
        const auto known = sessions.registry().profiles();
        // The welcome page would lie over everything.
        opened = known.isEmpty() ? windows.open() : windows.openInitial();
        if (!opened)
            return false;
        window = opened->window();
        if (known.isEmpty()) {
            QObject::connect(&sessions, &ProfileSessions::createFinished, opened,
                             [this](ProfileSessions::CreateResult, const QUuid &created) {
                                 opened->entries()->select(EntryKind::Profile, created);
                             });
            windows.holders()->expectNew(opened->entries()->window());
            sessions.create(u"Closing"_s, {}, std::move(password));
        } else if (sessions.session(known.first().id)->unlock(std::move(password))) {
            windows.holders()->expect(opened->entries()->window(), known.first().id);
        } else {
            return false;
        }
        if (!waitFor([&] { return opened->entries()->usedContext(); }, endingPatience))
            return false;
        id = opened->entries()->profile();
        window->resize(1200, 700);
        if (!QTest::qWaitForWindowExposed(window)
            || !waitFor([&] { return window->property("view").value<PageView *>(); }))
            return false;
        page = window->property("view").value<PageView *>();
        tabs = window->property("tabs").value<WindowTabs *>();
        tab = tabs->activeTab();
        return true;
    }

    // Another place in the same window, with a page of its own.
    bool choose(EntryKind kind)
    {
        opened->entries()->select(kind);
        const auto view = [this] { return window->property("view").value<PageView *>(); };
        if (!waitFor([&] { return view() && view() != page; }))
            return false;
        page = view();
        tabs = window->property("tabs").value<WindowTabs *>();
        tab = tabs->activeTab();
        return true;
    }

    void end(const QString &action)
    {
        if (action == u"window")
            window->close();
        else if (action == u"tab")
            tabs->requestClose(tab);
        else if (action == u"quit")
            windows.quit();
        else
            windows.closing()->closeEntry(opened->entries()->selectedEntry());
    }
    bool hasEnded(const QString &action)
    {
        if (action == u"window" || action == u"quit")
            return !window || !window->isVisible();
        if (action == u"tab")
            return tabs && tabs->rowOf(tab) < 0;
        return windows.sessions()->session(id)->state() == ProfileSession::State::Locked;
    }
    bool isKept()
    {
        return window && window->isVisible() && tabs && tabs->rowOf(tab) >= 0
                && opened->entries()->usedContext();
    }
    // The address as the kid sees it.
    QString shownInTheRow() const
    {
        const QQuickItem *field = findItem(window->contentItem(), [](QQuickItem *item) {
            return item->inherits("QQuickTextField");
        });
        return field ? field->property("address").toString() : QString();
    }
    Kind question() const { return page ? page->dialogs()->kind() : Kind::None; }

    BrowserWindows windows;
    QUuid id;
    QPointer<BrowserWindow> opened;
    QPointer<QQuickWindow> window;
    QPointer<PageView> page;
    QPointer<WindowTabs> tabs;
    TabId tab = TabListModel::NoTab;
};

} // namespace

class TestClosingNavigation : public QObject
{
    Q_OBJECT

public:
    explicit TestClosingNavigation(Engine &engine) : m_engine(engine) { }

private:
    // Only the first page of a new profile takes that long.
    int firstPagePatience(const Fixture &f)
    {
        return profilePagePatience(m_pagesWaited, f.id, endingPatience);
    }

    Engine &m_engine;
    QTemporaryDir m_folder;
    QSet<QUuid> m_pagesWaited;

private slots:
    void onItsWay_data()
    {
        QTest::addColumn<QString>("action");
        QTest::addColumn<QString>("way");
        QTest::addColumn<bool>("asks");
        for (const QString &action : actions) {
            for (const char *way : {"slow", "reload", "elsewhere"}) {
                for (const bool asks : {false, true}) {
                    QTest::addRow("%s, %s%s", qPrintable(action), way, asks ? ", page asks" : "")
                            << action << QString::fromLatin1(way) << asks;
                }
            }
        }
    }

    void onItsWay()
    {
        QFETCH(QString, action);
        QFETCH(QString, way);
        QFETCH(bool, asks);
        HoldingServer server;
        Fixture f(m_engine, m_folder.path());
        QVERIFY(f.open());
        const QUrl there = server.address(u"page"_s, asks, way == u"slow");
        f.page->open(there);
        QTRY_COMPARE_WITH_TIMEOUT(f.page->title(), u"Ready"_s, firstPagePatience(f));
        runWhenDrawn(f.page, u"document.title = 'Drawn'"_s);
        QTRY_COMPARE_WITH_TIMEOUT(f.page->title(), u"Drawn"_s, patience);
        // This counts as use by the kid. A page that nobody used may not ask.
        run(f.page,
            u"document.getElementById('work').value = 'my story';"
            "document.title = 'Written'"_s);
        QTRY_COMPARE_WITH_TIMEOUT(f.page->title(), u"Written"_s, patience);
        if (way != u"slow") {
            QTRY_VERIFY_WITH_TIMEOUT(!f.page->isLoading(), patience);
            server.holdNextPage();
            if (way == u"reload")
                f.page->reload();
            else
                f.page->open(server.address(u"next"_s));
            if (asks) {
                QTRY_COMPARE_WITH_TIMEOUT(f.question(),
                                          way == u"reload" ? Kind::Reload : Kind::Leave, patience);
                f.page->dialogs()->accept();
            }
        }
        QTRY_VERIFY_WITH_TIMEOUT(server.isHolding(), patience);
        QVERIFY(f.page->isLoading());

        f.end(action);
        if (asks) {
            const bool asked = waitFor([&] { return f.question() == Kind::Close; });
            QVERIFY2(asked, f.isKept() ? "Nothing was asked" : "It ended without asking");
            QVERIFY(f.isKept());
            f.page->dialogs()->dismiss();
            QVERIFY(f.isKept());
            QTRY_VERIFY(!f.page->isLoading());
            QCOMPARE(f.page->pendingAddress(), QString());
            QCOMPARE(QUrl(f.shownInTheRow()), there);
            run(f.page, u"document.title = document.getElementById('work').value"_s);
            QTRY_COMPARE_WITH_TIMEOUT(f.page->title(), u"my story"_s, patience);
            QVERIFY(f.isKept());
            f.end(action);
            QTRY_COMPARE_WITH_TIMEOUT(f.question(), Kind::Close, patience);
            f.page->dialogs()->accept();
        }
        QTRY_VERIFY_WITH_TIMEOUT(f.hasEnded(action), endingPatience);
        if (action == u"close")
            QVERIFY(!m_engine.profiles()->context(f.id));
    }

    // Closed just when the first page of a tab is asked for. Nobody has seen it, so it has nothing
    // against that, whether it still comes or not.
    void firstPageIsComing_data()
    {
        QTest::addColumn<EntryKind>("kind");
        QTest::addColumn<QString>("action");
        QTest::addColumn<QString>("moment");
        QTest::addColumn<bool>("isAlone");
        for (const auto &[kind, place] :
             {std::pair(EntryKind::Profile, "profile"), std::pair(EntryKind::Guest, "Guest"),
              std::pair(EntryKind::NoProfile, "No profile")}) {
            for (const QString &action : actions) {
                // It is always there.
                if (kind == EntryKind::NoProfile && action == u"close")
                    continue;
                for (const char *moment : {"before the request", "at the request", "at the answer",
                                           "before it moves on"}) {
                    for (const bool isAlone : {true, false}) {
                        QTest::addRow("%s, %s, %s%s", place, qPrintable(action), moment,
                                      isAlone ? "" : ", second tab")
                                << kind << action << QString::fromLatin1(moment) << isAlone;
                    }
                }
            }
        }
    }

    void firstPageIsComing()
    {
        QFETCH(EntryKind, kind);
        QFETCH(QString, action);
        QFETCH(QString, moment);
        QFETCH(bool, isAlone);
        HoldingServer server;
        Fixture f(m_engine, m_folder.path());
        QVERIFY(f.open());
        if (kind != EntryKind::Profile)
            QVERIFY(f.choose(kind));
        const EntryId entry = f.opened->entries()->selectedEntry();
        if (!isAlone) {
            f.page->open(server.address(u"page"_s));
            QTRY_COMPARE_WITH_TIMEOUT(f.page->title(), u"Ready"_s, firstPagePatience(f));
            QTRY_VERIFY_WITH_TIMEOUT(!f.page->isLoading(), patience);
            // It is asked, too, and takes so long that the other page is there meanwhile.
            run(f.page,
                u"onbeforeunload = () => { const end = Date.now() + 1500;"
                " while (Date.now() < end); }; document.title = 'Slow'"_s);
            QTRY_COMPARE_WITH_TIMEOUT(f.page->title(), u"Slow"_s, patience);
            f.tabs->add();
            f.tab = f.tabs->activeTab();
            QTRY_VERIFY(f.window->property("view").value<PageView *>() != f.page);
            f.page = f.window->property("view").value<PageView *>();
        }
        bool hasBegun = false;
        const auto close = [&] {
            hasBegun = true;
            f.end(action);
        };
        const bool isAtOnce = moment.startsWith(u"before"_s);
        if (!isAtOnce)
            server.setHook(u"first"_s, moment == u"at the answer", close);
        f.page->open(server.address(moment == u"before it moves on" ? u"moving"_s : u"first"_s));
        if (isAtOnce)
            close();
        QTRY_VERIFY_WITH_TIMEOUT(hasBegun, firstPagePatience(f));
        const auto hasEnded = [&] {
            return action == u"close" ? !f.opened || f.opened->entries()->selectedEntry() != entry
                                      : f.hasEnded(action);
        };
        const bool ended = waitFor(hasEnded, 20000);
        QVERIFY2(ended,
                 qPrintable(u"It stays, asking: %1, with %2"_s.arg(f.windows.closing()->isAsking())
                                    .arg(f.page ? f.page->title() : QString())));
    }

    // One new page after the other arrives while it is asked.
    void keepsMoving_data()
    {
        QTest::addColumn<QString>("action");
        for (const QString &action : actions)
            QTest::addRow("%s", qPrintable(action)) << action;
    }

    void keepsMoving()
    {
        QFETCH(QString, action);
        HoldingServer server;
        Fixture f(m_engine, m_folder.path());
        QVERIFY(f.open());
        f.page->open(server.address(u"moving"_s));
        QTRY_VERIFY_WITH_TIMEOUT(server.requests() > 5, firstPagePatience(f));
        f.end(action);
        QTRY_VERIFY_WITH_TIMEOUT(f.hasEnded(action), endingPatience);
    }

    // The kid goes somewhere, uses the new page while it still loads a picture, and closes.
    // A page can't ask before somebody used it, so not at the moment it arrives.
    void newPageAsks_data() { keepsMoving_data(); }

    void newPageAsks()
    {
        QFETCH(QString, action);
        HoldingServer server;
        Fixture f(m_engine, m_folder.path());
        QVERIFY(f.open());
        f.page->open(server.address(u"page"_s));
        QTRY_COMPARE_WITH_TIMEOUT(f.page->title(), u"Ready"_s, firstPagePatience(f));
        QTRY_VERIFY_WITH_TIMEOUT(!f.page->isLoading(), patience);

        const QUrl next = server.address(u"next"_s, true, true);
        f.page->open(next);
        QCOMPARE(QUrl(f.shownInTheRow()), next);
        QTRY_VERIFY_WITH_TIMEOUT(server.isHolding(), patience);
        runWhenDrawn(f.page, u"document.title = 'Used'"_s);
        QTRY_COMPARE_WITH_TIMEOUT(f.page->title(), u"Used"_s, patience);
        QVERIFY(f.page->isLoading());
        f.end(action);
        QTRY_COMPARE_WITH_TIMEOUT(f.question(), Kind::Close, patience);
        QVERIFY(Window(f.window).press(u"Stay here"_s));
        QTRY_COMPARE(f.question(), Kind::None);
        QVERIFY(f.isKept());
        QTRY_VERIFY(!f.page->isLoading());
        QCOMPARE(f.page->pendingAddress(), QString());
        QCOMPARE(QUrl(f.shownInTheRow()), next);
        // The page is still there, and it stays that way.
        run(f.page, u"document.title = 'Still here'"_s);
        QTRY_COMPARE_WITH_TIMEOUT(f.page->title(), u"Still here"_s, patience);
        QVERIFY(!f.page->isLoading());
        QVERIFY(f.isKept());
    }

    // One tab is on its way somewhere and has nothing against closing. Another one has.
    void anotherTabStays_data()
    {
        QTest::addColumn<bool>("atOnce");
        QTest::newRow("closed at once") << true;
        QTest::newRow("closed while the site is silent") << false;
    }

    void anotherTabStays()
    {
        QFETCH(bool, atOnce);
        HoldingServer server;
        Fixture f(m_engine, m_folder.path());
        QVERIFY(f.open());
        const QPointer<PageView> asking = f.page;
        asking->open(server.address(u"page"_s, true));
        QTRY_COMPARE_WITH_TIMEOUT(asking->title(), u"Ready"_s, firstPagePatience(f));
        runWhenDrawn(asking, u"document.title = 'Used'"_s);
        QTRY_COMPARE_WITH_TIMEOUT(asking->title(), u"Used"_s, patience);
        const TabId first = f.tab;

        f.tabs->add();
        f.tab = f.tabs->activeTab();
        QTRY_VERIFY(f.window->property("view").value<PageView *>() != asking);
        f.page = f.window->property("view").value<PageView *>();
        const QUrl there = server.address(u"there"_s);
        f.page->open(there);
        QTRY_COMPARE_WITH_TIMEOUT(f.page->title(), u"Ready"_s, patience);
        QTRY_VERIFY_WITH_TIMEOUT(!f.page->isLoading(), patience);
        f.page->open(server.address(u"held"_s));
        if (!atOnce)
            QTRY_VERIFY_WITH_TIMEOUT(server.isHolding(), patience);
        f.window->close();
        QTRY_COMPARE_WITH_TIMEOUT(asking->dialogs()->kind(), Kind::Close, patience);
        QCOMPARE(f.tabs->activeTab(), first);
        QVERIFY(Window(f.window).press(u"Stay here"_s));
        QTRY_COMPARE(asking->dialogs()->kind(), Kind::None);
        f.tabs->choose(f.tab);
        QVERIFY(f.isKept());
        // Its way ended when it was asked, so nothing may look as if it still went there.
        QTRY_VERIFY(!f.page->isLoading());
        QCOMPARE(f.page->pendingAddress(), QString());
        QTRY_COMPARE(QUrl(f.shownInTheRow()), there);
    }

    // A new tab has nothing else to show, so its page comes after all.
    void firstPageComesAfterStaying_data() { anotherTabStays_data(); }

    void firstPageComesAfterStaying()
    {
        QFETCH(bool, atOnce);
        HoldingServer server;
        Fixture f(m_engine, m_folder.path());
        QVERIFY(f.open());
        const QPointer<PageView> asking = f.page;
        asking->open(server.address(u"page"_s, true));
        QTRY_COMPARE_WITH_TIMEOUT(asking->title(), u"Ready"_s, firstPagePatience(f));
        runWhenDrawn(asking, u"document.title = 'Used'"_s);
        QTRY_COMPARE_WITH_TIMEOUT(asking->title(), u"Used"_s, patience);

        f.tabs->add();
        f.tab = f.tabs->activeTab();
        QTRY_VERIFY(f.window->property("view").value<PageView *>() != asking);
        f.page = f.window->property("view").value<PageView *>();
        const QUrl first = server.address(u"first"_s);
        server.holdNextPage(!atOnce);
        f.page->open(first);
        if (!atOnce)
            QTRY_VERIFY_WITH_TIMEOUT(server.isHolding(), patience);
        f.window->close();
        QTRY_COMPARE_WITH_TIMEOUT(asking->dialogs()->kind(), Kind::Close, patience);
        server.holdNextPage(false);
        QVERIFY(Window(f.window).press(u"Stay here"_s));
        QTRY_COMPARE_WITH_TIMEOUT(f.page->title(), u"Ready"_s, patience);
        QCOMPARE(QUrl(f.page->shownAddress()), first);
        QTRY_VERIFY(!f.page->isLoading());
        QVERIFY(!f.page->isEmpty());
        QVERIFY(f.isKept());
        QCOMPARE(asking->title(), u"Used"_s);
    }

    // The lists are only read once in a program, so test_closingfilters.py starts one for
    // each row. No page is there yet that could ask.
    void waitsForTheLists_data() { keepsMoving_data(); }

    void waitsForTheLists()
    {
        QFETCH(QString, action);
        const QString gate = qEnvironmentVariable("WAKABA_TEST_FILTER_HOLD");
        if (gate.isEmpty())
            QSKIP("test_closingfilters.py holds the lists back");
        const auto release = [&] {
            QFile file(QDir(gate).filePath(u"release"_s));
            if (!file.open(QIODevice::WriteOnly))
                qFatal("Can't let the lists go");
        };
        HoldingServer server;
        const auto released = qScopeGuard(release);
        Fixture f(m_engine, m_folder.path());
        QVERIFY(f.open());
        const QPointer<PageView> asked = f.page;
        f.page->open(server.address(u"page"_s));
        QTRY_VERIFY_WITH_TIMEOUT(!QDir(gate).entryList({u"held.*"_s}, QDir::Files).isEmpty(),
                                 patience);
        QVERIFY(f.page->isLoading());
        f.end(action);
        // The page is given up while the lists are still held. Alloy may need them to end.
        QTRY_VERIFY_WITH_TIMEOUT(!asked || !f.window
                                         || f.window->property("view").value<PageView *>() != asked,
                                 patience);
        release();
        QTRY_VERIFY_WITH_TIMEOUT(f.hasEnded(action), endingPatience);
        QCOMPARE(server.requests(), 0);
    }
};

WAKABA_BROWSER_TEST_MAIN(TestClosingNavigation)
#include "tst_closingnavigation.moc"
