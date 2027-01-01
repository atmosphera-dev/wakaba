// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// What happens after "Stop these messages".

#include "windowfortests.h"
#include "windowtabs.h"

#include <QElapsedTimer>

using namespace wakaba;
using namespace Qt::StringLiterals;
using Kind = PageDialogs::Kind;

class TestStopMessages : public QObject
{
    Q_OBJECT

public:
    explicit TestStopMessages(Engine &engine) : m_engine(engine) { }

private:
    Engine &m_engine;
    PageServer m_server;

    QUrl elsewhere(const QString &page) const
    {
        QUrl address = m_server.address(page);
        address.setHost(u"localhost"_s);
        return address;
    }
    bool said(const QString &text) const
    {
        // The engine notices only after some 500 messages that a loop has to end.
        return waitFor([&] { return m_server.said().contains(text); }, 4 * patience);
    }
    std::unique_ptr<Window> open(const QUrl &address)
    {
        m_server.clear();
        auto window = std::make_unique<Window>(m_engine, address);
        return QTest::qWaitForWindowActive(window->window) && said(u"ready"_s) ? std::move(window)
                                                                               : nullptr;
    }
    // Puts a frame into the page. It then runs what is posted to it.
    bool addFrame(const Window &window, const QUrl &address)
    {
        run(window.view,
            u"window.frame = document.createElement('iframe'); frame.src = '%1';"
            " document.body.append(frame)"_s.arg(address.toString()));
        return said(u"frame ready"_s);
    }
    static void runInFrame(const Window &window, const QString &script)
    {
        run(window.view, u"frame.contentWindow.postMessage(`%1`, '*')"_s.arg(script));
    }
    // Runs a script in the page, or in a new frame there.
    bool start(const Window &window, const QString &place, const QString &script)
    {
        if (place == u"page") {
            run(window.view, u"setTimeout(() => { %1 })"_s.arg(script));
            return true;
        }
        if (!addFrame(window,
                      place == u"frame" ? m_server.address(u"looping.html"_s)
                                        : elsewhere(u"looping.html"_s)))
            return false;
        runInFrame(window, script);
        return true;
    }
    // Answers the first message, and stops them at the second one.
    static bool stop(const Window &window)
    {
        for (int i = 0; i < 2; ++i) {
            const auto isAsked = [&] {
                return window.dialogs()->kind() != Kind::None
                        && window.dialogs()->canSilence() == (i > 0);
            };
            if (!waitFor(isAsked) || !window.press(i == 0 ? u"OK"_s : u"Stop these messages"_s))
                return false;
        }
        return true;
    }

private slots:
    void loops_data()
    {
        QTest::addColumn<QString>("script");
        QTest::addColumn<QString>("place");

        const QString work =
                u" const end = performance.now() + 300; while (performance.now() < end);"_s;
        const QList<std::pair<QString, QString>> scripts{
                {u"alert"_s, u"for (;;) alert('again')"_s},
                {u"confirm"_s, u"for (;;) confirm('again')"_s},
                {u"prompt"_s, u"for (;;) prompt('again')"_s},
                {u"with work"_s, u"for (;;) { alert('again');"_s + work + u" }"_s},
                {u"other loop"_s, u"alert('one'); alert('two'); for (;;);"_s},
                {u"async"_s, u"(async () => { for (;;) await alert('again'); })()"_s},
        };
        for (const QString &place : {u"page"_s, u"frame"_s, u"frame of another site"_s}) {
            for (const auto &[name, script] : scripts)
                QTest::addRow("%s, %s", qPrintable(name), qPrintable(place)) << script << place;
        }
    }

    void loops()
    {
        QFETCH(QString, script);
        QFETCH(QString, place);
        const auto window = open(m_server.address(u"dialogs.html"_s));
        QVERIFY(window);
        QVERIFY(start(*window, place, script));
        QVERIFY(stop(*window));
        QSignalSpy asked(window->dialogs(), &PageDialogs::changed);

        run(window->view, u"say('alive')"_s);
        if (place != u"page")
            runInFrame(*window, u"say('frame alive')"_s);
        QVERIFY(said(u"alive"_s));
        if (place != u"page")
            QVERIFY(said(u"frame alive"_s));
        QCOMPARE(window->dialogs()->kind(), Kind::None);
        QCOMPARE(asked.size(), 0);
    }

    // As soon as one loop is ended, the page starts the next one.
    void loopAfterLoop_data()
    {
        QTest::addColumn<QString>("place");
        for (const char *place : {"page", "frame", "frame of another site"})
            QTest::newRow(place) << QString::fromLatin1(place);
    }

    void loopAfterLoop()
    {
        QFETCH(QString, place);
        const auto window = open(m_server.address(u"dialogs.html"_s));
        QVERIFY(window);
        const QString script = u"setInterval(() => { for (;;) alert('again'); }, 10)"_s;
        QVERIFY(start(*window, place, script));
        QVERIFY(stop(*window));
        QSignalSpy asked(window->dialogs(), &PageDialogs::changed);
        QElapsedTimer sinceRefused;
        sinceRefused.start();
        connect(window->dialogs(), &PageDialogs::refused, this, [&] { sinceRefused.restart(); });
        const auto isQuiet = [&] { return sinceRefused.elapsed() > 500; };

        if (place == u"frame of another site") {
            // The page around it goes on, without the scripts of the frame.
            QVERIFY(waitFor(isQuiet, 4 * patience));
            run(window->view, u"say('alive')"_s);
            QVERIFY(said(u"alive"_s));
            QVERIFY(!window->view->isOwnPage());
        } else {
            QVERIFY(waitFor([&] { return window->view->isOwnPage(); }, 4 * patience));
            QVERIFY(waitFor(isQuiet, 4 * patience));
            // The kid can try again, and is asked again.
            m_server.clear();
            window->view->reload();
            QVERIFY(said(u"ready"_s));
            QVERIFY(!window->view->isOwnPage());
            run(window->view, u"alert('hello')"_s);
            QVERIFY(waitFor([&] { return window->dialogs()->message() == u"hello"; }));
            QVERIFY(window->press(u"OK"_s));
            return;
        }
        QCOMPARE(window->dialogs()->kind(), Kind::None);
        QCOMPARE(asked.size(), 0);
    }

    // The kid is told that the page can't be used, for as long as that is so.
    void stillBusy()
    {
        const auto window = open(m_server.address(u"dialogs.html"_s));
        QVERIFY(window);
        const auto isTold = [&] {
            return window->itemWith("text", u"This page is still busy."_s) != nullptr;
        };
        QVERIFY(start(*window, u"page"_s, u"alert('one'); alert('two'); for (;;);"_s));
        QVERIFY(stop(*window));
        run(window->view, u"say('alive')"_s);
        QVERIFY(waitFor(isTold));
        QVERIFY(!m_server.said().contains(u"alive"_s));
        QCOMPARE(window->dialogs()->kind(), Kind::None);
        QVERIFY(said(u"alive"_s));
        QVERIFY(waitFor([&] { return !isTold(); }));
        window->moveOnPage(60, 40);
        QVERIFY(waitFor([&] { return window->pointedText() == u"<h1>Lava</h1>"; }));
    }

    // The kid doesn't have to wait.
    void leavingInstead()
    {
        const auto window = open(m_server.address(u"dialogs.html"_s));
        QVERIFY(window);
        QVERIFY(start(*window, u"page"_s, u"alert('one'); alert('two'); for (;;);"_s));
        QVERIFY(stop(*window));
        m_server.clear();
        window->view->reload();
        QVERIFY(said(u"ready"_s));
        QVERIFY(!window->dialogs()->isStopping());
        run(window->view, u"alert('hello')"_s);
        QVERIFY(waitFor([&] { return window->dialogs()->message() == u"hello"; }));
        QVERIFY(window->press(u"OK"_s));
    }

    // A script that comes to its end by itself does the rest of its work.
    void noLoop()
    {
        const auto window = open(m_server.address(u"dialogs.html"_s));
        QVERIFY(window);
        run(window->view,
            u"setTimeout(() => { for (let i = 0; i < 10; ++i) alert(i); say('finished'); })"_s);
        QVERIFY(stop(*window));
        QVERIFY(said(u"finished"_s));
        QCOMPARE(window->dialogs()->kind(), Kind::None);
    }

    // A frame of another site shares its process with the page of that site in another tab,
    // which stands still while the frame asks.
    void otherPageOfTheSite()
    {
        m_server.clear();
        const Window window(m_engine, m_server.address(u"dialogs.html"_s), {600, 500},
                            QUrl(u"qrc:/TwoPages.qml"_s));
        auto *other = window.window->property("first").value<PageView *>();
        QVERIFY(QTest::qWaitForWindowActive(window.window));
        const auto areReady = [&](int count) {
            return waitFor([&] { return m_server.said().count(u"ready"_s) == count; });
        };
        QVERIFY(areReady(2));
        other->setProperty("address", elsewhere(u"dialogs.html"_s));
        QVERIFY(areReady(3));
        run(other, u"window.kept = 'lava'"_s);

        QVERIFY(addFrame(window, elsewhere(u"looping.html"_s)));
        runInFrame(window, u"for (;;) alert('again')"_s);
        QVERIFY(waitFor([&] { return window.dialogs()->kind() == Kind::Alert; }));
        run(other, u"say('waited, ' + kept)"_s);
        QTest::qWait(500);
        QVERIFY2(!m_server.said().contains(u"waited, lava"_s), "They share no process");

        QVERIFY(stop(window));
        QVERIFY(said(u"waited, lava"_s));
        run(other, u"setTimeout(() => say('goes on, ' + kept), 300)"_s);
        QVERIFY(said(u"goes on, lava"_s));
        run(window.view, u"say('alive')"_s);
        QVERIFY(said(u"alive"_s));
        runInFrame(window, u"say('frame alive')"_s);
        QVERIFY(said(u"frame alive"_s));
        // Only the page that was silenced is silent.
        run(other, u"alert('still allowed')"_s);
        QVERIFY(waitFor([&] { return other->dialogs()->message() == u"still allowed"; }));
        other->dialogs()->accept();
        QCOMPARE(window.dialogs()->kind(), Kind::None);
    }

    void busyTabIsLeftAlone_data()
    {
        QTest::addColumn<bool>("hidden");
        QTest::newRow("asking tab shown") << false;
        QTest::newRow("asking tab hidden") << true;
    }

    void busyTabIsLeftAlone()
    {
        QFETCH(bool, hidden);
        const auto window = open(m_server.address(u"dialogs.html"_s));
        QVERIFY(window);
        auto *tabs = window->window->property("tabs").value<WindowTabs *>();
        QVERIFY(tabs);
        const TabId askingId = tabs->activeTab();
        tabs->add();
        PageView *other = window->window->property("view").value<PageView *>();
        QVERIFY(other);
        other->open(elsewhere(u"dialogs.html"_s));
        QVERIFY(waitFor([&] { return m_server.said().count(u"ready"_s) == 2; }));
        tabs->add();
        const TabId idleId = tabs->activeTab();
        PageView *idle = window->window->property("view").value<PageView *>();
        QVERIFY(idle);
        idle->open(m_server.address(u"strict.html"_s));
        QVERIFY(waitFor([&] { return idle->title() == u"Strict" && !idle->isLoading(); }));
        QCOMPARE(tabs->rowCount(), 3);
        tabs->choose(askingId);
        QVERIFY(addFrame(*window, elsewhere(u"looping.html"_s)));
        QVERIFY(start(*window, u"page"_s, u"for (;;) alert('again')"_s));
        QVERIFY(waitFor([&] { return window->dialogs()->kind() == Kind::Alert; }));
        run(other,
            u"say('work started');"
            "const end = performance.now() + 6000;"
            "while (performance.now() < end);"
            "say('work finished')"_s);
        QVERIFY(said(u"work started"_s));
        QVERIFY(stop(*window));
        if (hidden) {
            tabs->choose(idleId);
            QVERIFY(!window->view->isVisible());
        }
        QVERIFY(said(u"work finished"_s));
        run(window->view, u"say('asking tab alive')"_s);
        QVERIFY(said(u"asking tab alive"_s));
        run(other, u"say('busy tab alive')"_s);
        QVERIFY(said(u"busy tab alive"_s));
        runInFrame(*window, u"say('idle frame alive')"_s);
        QVERIFY(said(u"idle frame alive"_s));
        QVERIFY(!other->isOwnPage());
        QCOMPARE(window->dialogs()->kind(), Kind::None);
        QCOMPARE(tabs->rowCount(), 3);
    }

    // An idle frame shares a process with another tab that is doing real work.
    // A pending probe in that process does not mean that it asked the question.
    void otherBusyPageIsLeftAlone()
    {
        m_server.clear();
        const Window window(m_engine, m_server.address(u"dialogs.html"_s), {600, 500},
                            QUrl(u"qrc:/TwoPages.qml"_s));
        auto *other = window.window->property("first").value<PageView *>();
        QVERIFY(QTest::qWaitForWindowActive(window.window));
        QVERIFY(waitFor([&] { return m_server.said().count(u"ready"_s) == 2; }));
        other->setProperty("address", elsewhere(u"dialogs.html"_s));
        QVERIFY(waitFor([&] { return m_server.said().count(u"ready"_s) == 3; }));
        QVERIFY(addFrame(window, elsewhere(u"looping.html"_s)));
        QVERIFY(start(window, u"page"_s, u"for (;;) alert('again')"_s));
        QVERIFY(waitFor([&] { return window.dialogs()->kind() == Kind::Alert; }));
        run(other,
            u"say('work started');"
            "const end = performance.now() + 6000;"
            "while (performance.now() < end);"
            "say('work finished')"_s);
        QVERIFY(said(u"work started"_s));
        QVERIFY(stop(window));
        QVERIFY(waitFor([&] { return m_server.said().contains(u"work finished"_s); }));
        run(window.view, u"say('asking page alive')"_s);
        QVERIFY(said(u"asking page alive"_s));
        run(other, u"say('other page alive')"_s);
        QVERIFY(said(u"other page alive"_s));
    }
};

WAKABA_BROWSER_TEST_MAIN(TestStopMessages)
#include "tst_stopmessages.moc"
