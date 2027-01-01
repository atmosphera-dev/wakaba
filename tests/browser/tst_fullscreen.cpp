// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// Pages and windows that fill the screen. Only the kid decides, and can always end it.

#include "programfortests.h"

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestFullScreen : public QObject
{
    Q_OBJECT

public:
    explicit TestFullScreen(Engine &engine) : m_engine(engine) { }

private:
    BrowserWindow *openPage(EntryKind kind = EntryKind::NoProfile, const QUuid &profile = {})
    {
        BrowserWindow *window = m_program->windows->open(kind, profile);
        if (!Program::isShown(window) || (!profile.isNull() && !Program::unlock(window))
            || !m_program->open(window, u"fullscreen.html"_s, u"Full screen"_s)
            || !Program::use(window))
            return nullptr;
        // The engine drops clicks until the page was drawn.
        runWhenDrawn(Program::pageOf(window), u"say('drawn')"_s);
        if (!waitFor([&] { return said(u"drawn"_s) == 1; }))
            return nullptr;
        m_program->server.clear();
        return window;
    }
    qsizetype said(const QString &what) const { return m_program->server.said().count(what); }
    static bool fills(const BrowserWindow *window)
    {
        return window->window()->windowStates().testFlag(Qt::WindowFullScreen);
    }
    // What the page itself says.
    bool thinksItFills(const BrowserWindow *window) const
    {
        static int number = 0;
        const QString asked = u"fills %1 "_s.arg(++number);
        run(Program::pageOf(window), u"say('%1' + !!document.fullscreenElement)"_s.arg(asked));
        return !waitFor([&] { return said(asked + u"false"_s) + said(asked + u"true"_s) == 1; })
                || said(asked + u"true"_s) == 1;
    }
    static void press(const BrowserWindow *window, int key, Qt::KeyboardModifiers modifiers = {})
    {
        QTest::keyClick(window->window(), Qt::Key(key), modifiers);
    }
    static void clickFilm(const BrowserWindow *window)
    {
        const Window shown(window->window());
        QTest::mouseClick(window->window(), Qt::LeftButton, {}, shown.place(50, 50));
    }
    bool fill(const BrowserWindow *window)
    {
        const qsizetype before = said(u"full"_s);
        clickFilm(window);
        const PageFullScreen *full = Program::pageOf(window)->fullScreen();
        return waitFor([&] { return full->isActive() && said(u"full"_s) == before + 1; });
    }

private slots:
    void init() { m_program = std::make_unique<Program>(m_engine); }
    void cleanup() { m_program.reset(); }

    void kidEndsIt_data()
    {
        QTest::addColumn<int>("key");
        QTest::newRow("Escape") << int(Qt::Key_Escape);
        QTest::newRow("F11") << int(Qt::Key_F11);
    }

    void kidEndsIt()
    {
        QFETCH(int, key);
        const BrowserWindow *window = openPage();
        QVERIFY(window);
        const PageFullScreen *full = Program::pageOf(window)->fullScreen();
        QSignalSpy entered(full, &PageFullScreen::entered);
        for (int time = 1; time <= 2; ++time) {
            QVERIFY(fill(window));
            QVERIFY(fills(window));
            QCOMPARE(full->site(), siteName(m_program->server.address({})));
            QCOMPARE(entered.size(), time);
            press(window, key);
            // At once, whatever the page thinks of it.
            QVERIFY(!full->isActive());
            QVERIFY(!fills(window));
            QTRY_COMPARE(said(u"not full"_s), time);
        }
        QCOMPARE(said(u"key Escape"_s) + said(u"key F11"_s), 0);
    }

    // Only the page, and above it whose it is. Each time.
    void whatIsSeen()
    {
        const BrowserWindow *window = openPage();
        QVERIFY(window);
        const Window shown(window->window());
        const QString site = siteName(m_program->server.address({}));
        const auto note = [&] { return shown.itemWith("site", site); };
        const auto hasBars = [&] {
            return shown.button(u"No profile"_s) && shown.itemWith("label", u"Settings"_s)
                    && shown.itemWith("objectName", u"sourceLines"_s);
        };
        QVERIFY(hasBars());
        QVERIFY(!note());
        for (int time = 1; time <= 2; ++time) {
            QVERIFY(fill(window));
            QVERIFY(note());
            QVERIFY(!shown.button(u"No profile"_s));
            QVERIFY(!shown.itemWith("label", u"Settings"_s));
            QVERIFY(!shown.itemWith("objectName", u"sourceLines"_s));
            QTRY_COMPARE(shown.view->size().toSize(), window->window()->size());
            QCOMPARE(shown.view->mapToScene({}), QPointF());
            // It leaves again, and the page stays.
            QTRY_VERIFY_WITH_TIMEOUT(!note(), patience);
            QVERIFY(shown.view->fullScreen()->isActive());
            press(window, Qt::Key_Escape);
            QVERIFY(hasBars());
            QVERIFY(!note());
        }
        // Also when it ends early.
        QVERIFY(fill(window));
        QVERIFY(note());
        press(window, Qt::Key_Escape);
        QVERIFY(!note());
    }

    // What the kid wants to use then is in the bars.
    void keysOfTheBars_data()
    {
        QTest::addColumn<int>("key");
        QTest::newRow("search") << int(Qt::Key_F);
        QTest::newRow("address") << int(Qt::Key_L);
    }

    void keysOfTheBars()
    {
        QFETCH(int, key);
        const BrowserWindow *window = openPage();
        QVERIFY(window && fill(window));
        press(window, key, Qt::ControlModifier);
        QVERIFY(!Program::pageOf(window)->fullScreen()->isActive());
        QVERIFY(!fills(window));
        QCOMPARE(Program::pageOf(window)->search()->isActive(), key == Qt::Key_F);
        const QQuickItem *field = window->window()->activeFocusItem();
        QVERIFY(field && field->inherits("QQuickTextField"));
    }

    void pageEndsIt()
    {
        const BrowserWindow *window = openPage();
        QVERIFY(window && fill(window));
        clickFilm(window);
        QTRY_VERIFY(!Program::pageOf(window)->fullScreen()->isActive());
        QVERIFY(!fills(window));
    }

    void afterAKey()
    {
        const BrowserWindow *window = openPage();
        QVERIFY(window);
        Program::pageOf(window)->forceActiveFocus();
        press(window, Qt::Key_G);
        QTRY_VERIFY(Program::pageOf(window)->fullScreen()->isActive());
    }

    // For the engine this is a click, but not for Wakaba. The engine may refuse it, too, or the page
    // begins and is told to stop.
    void notByItself()
    {
        const BrowserWindow *window = openPage();
        QVERIFY(window);
        const PageView *view = Program::pageOf(window);
        QSignalSpy entered(view->fullScreen(), &PageFullScreen::entered);
        const auto tries = [&] {
            const qsizetype before = said(u"tried"_s);
            run(view, u"fill().finally(() => say('tried'))"_s);
            return waitFor([&] { return said(u"tried"_s) == before + 1; });
        };
        QVERIFY(tries());
        QTRY_VERIFY(!thinksItFills(window));
        QVERIFY(!fills(window));

        // A click counts once.
        QVERIFY(fill(window));
        press(window, Qt::Key_Escape);
        QTRY_VERIFY(!thinksItFills(window));
        QVERIFY(tries());
        QTRY_VERIFY(!thinksItFills(window));
        QCOMPARE(entered.size(), 1);
        QVERIFY(!fills(window));
    }

    void pageThatHangs()
    {
        const BrowserWindow *window = openPage();
        QVERIFY(window && fill(window));
        run(Program::pageOf(window),
            u"{ const asked = new XMLHttpRequest; asked.open('GET', '/say?hangs', false);"
            "asked.send(); const end = Date.now() + 6000; while (Date.now() < end); say('goes on') }"_s);
        QTRY_COMPARE(said(u"hangs"_s), 1);
        press(window, Qt::Key_Escape);
        QVERIFY(!Program::pageOf(window)->fullScreen()->isActive());
        QVERIFY(!fills(window));
        QCOMPARE(said(u"goes on"_s), 0);
        QTRY_COMPARE_WITH_TIMEOUT(said(u"not full"_s), 1, patience);
    }

    void otherThingsEndIt_data()
    {
        QTest::addColumn<QString>("what");
        for (const char *what : {"new tab", "other tab", "reload", "alert", "file", "download",
                                 "place", "outside link", "closing"})
            QTest::newRow(what) << QString::fromLatin1(what);
    }

    void otherThingsEndIt()
    {
        QFETCH(QString, what);
        const ScopedQuickDialogs inProcess;
        BrowserWindow *window = openPage();
        QVERIFY(window);
        const QPointer<PageView> view = Program::pageOf(window);
        WindowTabs *tabs = Program::tabsOf(window);
        const qint64 tab = tabs->activeTab();
        if (what == u"other tab") {
            tabs->add();
            const qint64 other = tabs->activeTab();
            tabs->choose(tab);
            QVERIFY(fill(window));
            tabs->choose(other);
        } else {
            QVERIFY(fill(window));
            if (what == u"new tab")
                press(window, Qt::Key_T, Qt::ControlModifier);
            else if (what == u"reload")
                press(window, Qt::Key_F5);
            else if (what == u"alert")
                run(view, u"alert('Well?')"_s);
            else if (what == u"file")
                run(view, u"file.click()"_s);
            else if (what == u"download")
                run(view,
                    u"{ const a = document.createElement('a'); a.download = 'a.txt';"
                    "a.href = URL.createObjectURL(new Blob(['x'])); a.click() }"_s);
            else if (what == u"place")
                window->entries()->selectGuest();
            else if (what == u"outside link")
                QVERIFY(window->openFromOutside(
                        startAddress({m_program->server.address(u"volcano.html"_s).toString()})));
            else
                m_program->windows->closing()->closeWindow(window->entries()->window());
        }
        QTRY_VERIFY_WITH_TIMEOUT(!view || !view->fullScreen()->isActive(), patience);
        if (what != u"closing")
            QTRY_VERIFY(!fills(window));
        if (what == u"alert")
            view->dialogs()->accept();
    }

    void lockingEndsIt()
    {
        const QUuid home = m_program->addProfile(u"home"_s);
        const BrowserWindow *window = openPage(EntryKind::Profile, home);
        QVERIFY(window && fill(window));
        m_program->windows->sessions()->lockAll(ProfileSession::LockReason::Kid);
        QTRY_VERIFY(!fills(window));
        QVERIFY(m_program->allLock());
        QVERIFY(!fills(window));
    }

    // With its bars, and also where there is no page.
    void window()
    {
        const BrowserWindow *window = openPage();
        QVERIFY(window);
        press(window, Qt::Key_F11);
        QVERIFY(fills(window));
        QVERIFY(!Program::pageOf(window)->fullScreen()->isActive());
        QVERIFY(Window(window->window()).button(u"No profile"_s));
        QVERIFY(fill(window));
        press(window, Qt::Key_Escape);
        QVERIFY(fills(window));
        QVERIFY(!Program::pageOf(window)->fullScreen()->isActive());
        // This one is for the page.
        press(window, Qt::Key_Escape);
        QTRY_COMPARE(said(u"key Escape"_s), 1);
        QVERIFY(fills(window));
        press(window, Qt::Key_T, Qt::ControlModifier);
        press(window, Qt::Key_F11);
        QVERIFY(!fills(window));
    }

private:
    Engine &m_engine;
    std::unique_ptr<Program> m_program;
};

WAKABA_BROWSER_TEST_MAIN(TestFullScreen)
#include "tst_fullscreen.moc"
