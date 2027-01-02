// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// The menu of the program and what it does with real windows: another window, "About",
// and quitting with everything that is asked on the way.

#include "browserwindows.h"
#include "downloadlist.h"
#include "publicationfortests.h"
#include "savetarget.h"
#include "testfiles.h"
#include <QSemaphore>
#include <QThreadPool>
#include <QScopeGuard>
#include "fileserver.h"
#include "windowfortests.h"
#include "windowtabs.h"

#include <QAccessible>
#include <QPointer>
#include <QTemporaryDir>

#include <memory>

using namespace wakaba;
using namespace Qt::StringLiterals;
using Kind = PageDialogs::Kind;

namespace {

// A new window is drawn before its page gets any time, which takes long where there is no
// graphics card or the computer is busy.
constexpr int openingPatience = 60000;

// Theme.bothSidesFrom, and the slim column of profiles beside it: only then the source starts
// visible.
constexpr int initialSourceMinimumWidth = 768;

bool hasInitialSourceWidth(int width)
{
    return width >= initialSourceMinimumWidth;
}

QString initialSourceLayoutReason(const QSize &clientSize)
{
    if (hasInitialSourceWidth(clientSize.width()))
        return {};
    return u"the screen is too small: client size %1x%2; required width %3"_s
            .arg(clientSize.width())
            .arg(clientSize.height())
            .arg(initialSourceMinimumWidth);
}

const QString hideSource = u"Hide the source"_s;
const QStringList emptyEntries{u"New tab"_s,  u"New window"_s,   hideSource,
                               u"Settings"_s, u"About Wakaba"_s, u"Quit"_s};
const QStringList entries{u"New tab"_s, u"New window"_s, u"Find in page"_s, hideSource,
                          u"Settings"_s, u"About Wakaba"_s, u"Quit"_s};

QAccessibleInterface *accessible(QObject *item)
{
    return QAccessible::queryAccessibleInterface(item);
}

// A reader only presses what says that it can be pressed.
bool pressAccessible(QObject *item)
{
    const QString press = QAccessibleActionInterface::pressAction();
    QAccessibleActionInterface *actions = item ? accessible(item)->actionInterface() : nullptr;
    if (!actions || !actions->actionNames().contains(press))
        return false;
    actions->doAction(press);
    return true;
}

} // namespace

class TestQuitting : public QObject
{
    Q_OBJECT

public:
    explicit TestQuitting(Engine &engine) : m_engine(engine) { }

private:
    Engine &m_engine;
    PageServer m_server;
    FileServer m_files;
    std::unique_ptr<QTemporaryDir> m_folder;
    // Longer than the windows.
    std::unique_ptr<DownloadList> m_downloads;
    std::unique_ptr<BrowserWindows> m_windows;
    std::unique_ptr<QSignalSpy> m_allClosed;

    using Open = QPointer<QQuickWindow>;

    // What did not happen in time, and how everything was then.
    QString m_missing;

    template <typename Condition>
    bool comes(const char *what, Condition condition, int timeout = patience)
    {
        if (QTest::qWaitFor(condition, timeout))
            return true;
        // What comes later may only be missing because of it.
        if (m_missing.isEmpty())
            m_missing = u"waited for %1; %2"_s.arg(QLatin1StringView(what), state());
        return false;
    }
    QString state() const
    {
        QStringList parts;
        for (const BrowserWindow *opened : m_windows->windows()) {
            const QQuickWindow *window = opened->window();
            const auto *view = window->property("view").value<PageView *>();
            parts << u"window '%1'%2%3%4%5 question %6"_s.arg(
                    view->title(), window->isVisible() ? u""_s : u" hidden"_s,
                    window->isExposed() ? u""_s : u" not exposed"_s,
                    window->isActive() ? u" active"_s : u""_s,
                    view->isLoading() ? u" loading"_s : u""_s,
                    QVariant::fromValue(view->dialogs()->kind()).toString());
        }
        for (int row = 0; row < m_downloads->rowCount(); ++row) {
            const QModelIndex index = m_downloads->index(row);
            parts << u"download phase %1 progress %2"_s
                             .arg(m_downloads->data(index, DownloadList::PhaseRole).toInt())
                             .arg(m_downloads->data(index, DownloadList::ProgressRole).toDouble());
        }
        parts << u"files asked for %1, stopped halfway %2"_s.arg(m_files.filesAskedFor)
                         .arg(m_files.stopped());
        parts << u"page requests %1"_s.arg(m_server.requests().size());
        parts << (m_windows->closing()->isAsking() ? u"quitting"_s : u"not quitting"_s);
        return parts.join(u"; "_s);
    }

    Open openPlace(bool guest = false, const QUrl &address = {}, const QUrl &otherAddress = {})
    {
        const BrowserWindow *opened = m_windows->open(
                guest ? EntryKind::Guest : EntryKind::NoProfile, {}, address, otherAddress);
        return opened ? opened->window() : nullptr;
    }
    static bool isGuest(const Open &open)
    {
        return Window(open).itemWith("title", u"Guest"_s)
                || Window(open).itemWith("text", u"Guest: kept until you close this window"_s);
    }
    bool isReady(const Open &open, const QString &title)
    {
        const PageView *view = Window(open).view;
        const auto isThere = [&] { return view->title() == title && !view->isLoading(); };
        return comes("the page", isThere, openingPatience)
                && comes("the window on screen", [&] { return open->isExposed(); });
    }
    Open openWindow(const QString &page = u"dialogs.html"_s, const QString &title = u"Dialogs"_s,
                    bool guest = false)
    {
        const Open open = openPlace(guest, m_server.address(page));
        return open && isReady(open, title) && use(open) ? open : nullptr;
    }
    // One whose page wants to be asked before it is closed.
    Open openAsking(bool guest = false)
    {
        const Open open = openWindow(u"dialogs.html"_s, u"Dialogs"_s, guest);
        if (!open)
            return nullptr;
        run(Window(open).view,
            u"onbeforeunload = event => event.preventDefault(); document.title = 'asks'"_s);
        return isReady(open, u"asks"_s) ? open : nullptr;
    }
    bool addAskingTab(const Open &open)
    {
        if (!use(open))
            return false;
        auto *tabs = open->property("tabs").value<WindowTabs *>();
        tabs->add();
        Window(open).view->open(m_server.address(u"dialogs.html"_s));
        if (!isReady(open, u"Dialogs"_s))
            return false;
        run(Window(open).view,
            u"onbeforeunload = event => event.preventDefault(); document.title = 'asks'"_s);
        return isReady(open, u"asks"_s);
    }
    // Until the engine has drawn a page it drops clicks. Asked again, because the page may
    // still be arriving.
    bool isDrawn(const Window &window)
    {
        const auto says = [&] {
            run(window.view,
                u"requestAnimationFrame(() => requestAnimationFrame(() => {"
                " if (performance.getEntriesByType('paint').length) document.title = 'drawn' }))"_s);
            return QTest::qWaitFor([&] { return window.view->title() == u"drawn"; }, 300);
        };
        return comes("the page to be drawn", says, openingPatience);
    }
    // One that is saving a file, which goes no further by itself.
    Open openSaving(bool guest = false)
    {
        const Open open = openPlace(guest);
        if (!open || !useDownloads(open, m_downloads.get())
            || !openAddress(open, m_files.address(u"/page?kind=link&target=/slow"_s)))
            return nullptr;
        const Window window(open);
        const QPoint button = window.place(50, 50);
        const auto phase = [&] {
            return m_downloads->rowCount() == 0
                    ? -1
                    : m_downloads->data(m_downloads->index(0), DownloadList::PhaseRole).toInt();
        };
        // Not by looking for its color: taking pictures of a window keeps the engine from
        // working, on a slow computer for seconds each.
        if (!use(open) || !isDrawn(window))
            return nullptr;
        QTest::mouseMove(open, button);
        QTest::mouseClick(open, Qt::LeftButton, {}, button);
        if (!comes("the question where to save", [&] { return phase() == DownloadList::Asking; }))
            return nullptr;
        m_downloads->save(
                m_downloads->data(m_downloads->index(0), DownloadList::IdRole).toLongLong(),
                u"volcano.bin"_s, 0);
        const bool saves =
                comes("the file being saved", [&] { return phase() == DownloadList::Saving; });
        return saves ? open : nullptr;
    }

    bool use(const Open &open)
    {
        open->requestActivate();
        return comes("the window to become active", [&] { return open->isActive(); });
    }
    // The window can be gone before the key is let go.
    static void press(const Open &open, Qt::Key key)
    {
        QTest::keyPress(open, key);
        if (open)
            QTest::keyRelease(open, key);
    }
    static void quit(const Open &open) { QTest::keyPress(open, Qt::Key_Q, Qt::ControlModifier); }
    static bool isAsked(const Open &open) { return open && Window(open).itemWith("ready", true); }
    static QQuickItem *question(const Open &open, const QString &text)
    {
        return open ? Window(open).itemWith("text", text) : nullptr;
    }
    qsizetype count() const { return m_windows->windows().size(); }

    static QStringList menuTexts(const Open &open)
    {
        QStringList texts;
        const std::function<void(QQuickItem *)> look = [&](QQuickItem *item) {
            if (!item->isVisible())
                return;
            if (item->inherits("QQuickMenuItem"))
                texts << item->property("text").toString();
            const auto children = item->childItems();
            for (QQuickItem *child : children)
                look(child);
        };
        look(open->contentItem());
        return texts;
    }
    static bool openMenu(const Open &open)
    {
        press(open, Qt::Key_F10);
        return QTest::qWaitFor([&] { return !menuTexts(open).isEmpty(); });
    }
    // With the keyboard alone.
    static bool choose(const Open &open, const QString &text)
    {
        if (!openMenu(open) || !menuTexts(open).contains(text))
            return false;
        for (qsizetype i = 0; i < menuTexts(open).indexOf(text); ++i)
            press(open, Qt::Key_Down);
        press(open, Qt::Key_Return);
        return true;
    }

private slots:
    void fixedMinimums()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        BrowserWindows windows(&m_engine, directory.path());
        const Open browser = windows.open()->window();
        const Open welcome = windows.openInitial()->window();
        QCOMPARE(browser->minimumSize(), QSize(480, 320));
        QCOMPARE(welcome->minimumSize(), QSize(480, 320));
        browser->close();
        welcome->close();
        QTRY_VERIFY(!browser && !welcome);
    }

    void init()
    {
        m_missing.clear();
        m_server.clear();
        m_files.filesAskedFor = 0;
        m_folder = std::make_unique<QTemporaryDir>();
        m_downloads = std::make_unique<DownloadList>(QStringList{m_folder->path()});
        m_windows = std::make_unique<BrowserWindows>(&m_engine);
        m_allClosed = std::make_unique<QSignalSpy>(m_windows.get(), &BrowserWindows::allClosed);
    }
    // Alloy keeps one empty process ready for the next page.
    void cleanup()
    {
        m_windows.reset();
        m_files.loseConnection();
        QTRY_VERIFY_WITH_TIMEOUT(pageProcesses().size() <= 1, patience);
    }

    void initialSourceLayoutWidth_data()
    {
        QTest::addColumn<int>("width");
        QTest::addColumn<bool>("enough");
        QTest::newRow("640") << 640 << false;
        QTest::newRow("700") << 700 << false;
        QTest::newRow("767") << 767 << false;
        QTest::newRow("768") << 768 << true;
        QTest::newRow("1000") << 1000 << true;
        QTest::newRow("1265") << 1265 << true;
    }
    void initialSourceLayoutWidth()
    {
        QFETCH(int, width);
        QFETCH(bool, enough);
        QCOMPARE(hasInitialSourceWidth(width), enough);
        QCOMPARE(initialSourceLayoutReason(QSize(width, 800)),
                 enough ? QString()
                        : u"the screen is too small: client size %1x800; required width 768"_s.arg(
                                  width));
    }

    void entriesOfTheMenu()
    {
        const Open open = openWindow();
        QVERIFY2(open, qPrintable(m_missing));
        const QString reason = initialSourceLayoutReason(open->size());
        if (!reason.isEmpty())
            QSKIP(qPrintable(reason));
        QVERIFY(openMenu(open));
        QCOMPARE(menuTexts(open), entries);
        press(open, Qt::Key_Escape);
        QTRY_VERIFY(menuTexts(open).isEmpty());
        // The page has the keyboard again.
        QTRY_VERIFY(Window(open).view->hasActiveFocus());
    }

    void popupAndTabsShareTheWindowsContext_data()
    {
        QTest::addColumn<bool>("guest");
        QTest::newRow("no profile") << false;
        QTest::newRow("guest") << true;
    }

    void popupAndTabsShareTheWindowsContext()
    {
        QFETCH(bool, guest);
        const Open open = openPlace(guest, m_server.address(u"popups.html"_s));
        QVERIFY(open);
        QVERIFY(isReady(open, u"Popups"_s));
        QVERIFY(use(open));
        const Window opener(open);
        const QPointer<BrowsingContext> context = opener.view->context();
        QVERIFY(context);
        auto *tabs = open->property("tabs").value<WindowTabs *>();
        QVERIFY(tabs);
        const TabId openerId = tabs->activeTab();
        tabs->add();
        const TabId emptyId = tabs->activeTab();
        QCOMPARE(Window(open).view->context(), context.data());
        tabs->choose(openerId);
        QVERIFY(isDrawn(opener));
        QTest::mouseClick(open, Qt::LeftButton, {}, opener.place(100, 120));
        QTRY_COMPARE(tabs->rowCount(), 3);
        QVERIFY(isReady(open, u"Opened"_s));
        const QPointer<PageView> popup = Window(open).view;
        QCOMPARE(popup->context(), context.data());
        tabs->requestClose(openerId);
        QTRY_COMPARE(tabs->rowCount(), 2);
        QVERIFY(context);
        QCOMPARE(Window(open).view, popup.data());
        run(popup, u"document.title = 'after opener'"_s);
        QTRY_COMPARE(popup->title(), u"after opener"_s);
        tabs->requestClose(emptyId);
        QTRY_COMPARE(tabs->rowCount(), 1);
        QVERIFY(context);
        open->close();
        QTRY_VERIFY(!open);
        QTRY_VERIFY(!context);
    }

    void startingAddressKeepsItsFallback()
    {
        const QUrl first = m_server.address(u"dialogs.html"_s);
        const QUrl fallback = m_server.address(u"colors.html"_s);
        const Open open = openPlace(false, first, fallback);
        QVERIFY(open);
        QVERIFY(isReady(open, u"Dialogs"_s));
    }

    void newTabFromTheMenu()
    {
        const Open open = openWindow();
        QVERIFY(open);
        auto *tabs = open->property("tabs").value<WindowTabs *>();
        QVERIFY(tabs);
        QVERIFY(choose(open, u"New tab"_s));
        QTRY_COMPARE(tabs->rowCount(), 2);
        QVERIFY(Window(open).view->isEmpty());
        QTest::keyClick(open, Qt::Key_T, Qt::ControlModifier);
        QTRY_COMPARE(tabs->rowCount(), 3);
    }

    void anotherWindow()
    {
        const Open first = openWindow();
        QVERIFY2(first, qPrintable(m_missing));
        QVERIFY(choose(first, u"New window"_s));
        QTRY_COMPARE(count(), 2);
        const Open second = m_windows->windows().last()->window();
        QVERIFY(QTest::qWaitForWindowExposed(second));
        // It is empty, and it is a whole window with a menu of its own.
        QVERIFY(Window(second).view->isEmpty());
        QTRY_VERIFY(Window(second).view->context());
        QVERIFY(Window(second).view->context() != Window(first).view->context());
        QVERIFY2(use(second), qPrintable(m_missing));
        const QString reason = initialSourceLayoutReason(second->size());
        if (!reason.isEmpty())
            QSKIP(qPrintable(reason));
        QVERIFY(openMenu(second));
        QCOMPARE(menuTexts(second), emptyEntries);
        press(second, Qt::Key_Escape);

        QVERIFY(openAddress(second, m_server.address(u"colors.html"_s)));
        QTRY_VERIFY_WITH_TIMEOUT(m_server.requests().contains(u"/colors.html "_s), patience);
        QTRY_VERIFY_WITH_TIMEOUT(!Window(second).view->isLoading(), patience);
        const QPointer<QObject> context = Window(second).view->context();
        second->close();
        QTRY_VERIFY_WITH_TIMEOUT(!second, patience);
        QTRY_VERIFY(!context);
        QCOMPARE(m_allClosed->size(), 0);

        // The first one doesn't mind.
        run(Window(first).view, u"say('still here')"_s);
        QTRY_VERIFY_WITH_TIMEOUT(m_server.said().contains(u"still here"_s), patience);
        first->close();
        QVERIFY2(comes("the end", [&] { return m_allClosed->size() == 1; }), qPrintable(m_missing));
    }

    // The window of a guest leads to another guest, with a session of its own.
    void newWindowOfAGuest()
    {
        const Open first = openWindow();
        QVERIFY(first);
        const Open guest = openPlace(true);
        QVERIFY(guest);
        QVERIFY(QTest::qWaitForWindowExposed(guest));
        QVERIFY(isGuest(guest));
        QVERIFY(Window(guest).view->isEmpty());
        QVERIFY(question(guest, u"Guest starts fresh in every window."_s));
        QVERIFY(question(guest, u"Sites can store things here until you close this window. Then it's all gone."_s));
        // It is there a little later than the window.
        QTRY_VERIFY(Window(guest).view->context());
        const QPointer<BrowsingContext> context = Window(guest).view->context();
        QVERIFY(context != Window(first).view->context());
        QVERIFY(use(guest));
        auto *mode = question(guest, u"Guest: kept until you close this window"_s);
        QVERIFY(mode);
        QVERIFY(pressAccessible(mode));
        QTRY_VERIFY(Window(guest).itemWith("explained", true));
        QVERIFY(choose(guest, u"New window"_s));
        QTRY_COMPARE(count(), 3);
        const Open another = m_windows->windows().last()->window();
        QVERIFY(another);
        QVERIFY(QTest::qWaitForWindowExposed(another));
        QVERIFY(isGuest(another));
        QTRY_VERIFY(Window(another).view->context());
        QVERIFY(context != Window(another).view->context());
        QVERIFY(use(another));
        const QString reason = initialSourceLayoutReason(another->size());
        if (!reason.isEmpty())
            QSKIP(qPrintable(reason));
        QVERIFY(openMenu(another));
        QCOMPARE(menuTexts(another), emptyEntries);
        press(another, Qt::Key_Escape);
        another->close();
        QTRY_VERIFY(!another);
        const QPointer<QQuickWindow> kept = first;
        guest->close();
        QTRY_VERIFY(!guest);
        QTRY_VERIFY(!context);
        QVERIFY(kept);
        QCOMPARE(count(), 1);
    }

    // Nothing is in it that could be asked, so it goes the first time.
    void emptyWindow()
    {
        const Open first = openPlace();
        const Open second = openPlace();
        QVERIFY(first && second);
        QVERIFY(QTest::qWaitForWindowExposed(first) && QTest::qWaitForWindowExposed(second));
        // Let the second window take the keyboard before closing it. Otherwise use(first)
        // can see its old focus while the compositor's leave/enter events are still coming.
        QVERIFY(use(second));
        second->close();
        QTRY_VERIFY(!second);
        QVERIFY2(use(first), qPrintable(m_missing));
        quit(first);
        QTRY_COMPARE(m_allClosed->size(), 1);
        QTRY_VERIFY(!first);
    }

    void source()
    {
        const Open open = openWindow();
        QVERIFY2(open, qPrintable(m_missing));
        const QString reason = initialSourceLayoutReason(open->size());
        if (!reason.isEmpty())
            QSKIP(qPrintable(reason));
        const auto isShown = [&] { return Window(open).itemWith("objectName", u"sourceLines"_s); };
        QVERIFY(isShown());
        QVERIFY(choose(open, hideSource));
        QTRY_VERIFY(!isShown());
        QVERIFY(openMenu(open));
        QVERIFY(menuTexts(open).contains(u"Show the source"_s));
        press(open, Qt::Key_Escape);
        QTRY_VERIFY(menuTexts(open).isEmpty());
        QVERIFY(choose(open, u"Show the source"_s));
        QTRY_VERIFY(isShown());
    }

    void aboutFromMark()
    {
        const Open open = openWindow();
        QVERIFY2(open, qPrintable(m_missing));
        const Window window(open);
        auto *mark = window.itemWith("label", u"About Wakaba"_s);
        QVERIFY(mark);
        window.click(mark);
        QTRY_VERIFY(question(open, u"Chromium"_s));
        press(open, Qt::Key_Escape);
        QTRY_VERIFY(mark->hasActiveFocus());
        press(open, Qt::Key_Return);
        QTRY_VERIFY(question(open, u"Chromium"_s));
        press(open, Qt::Key_Escape);
        QTRY_VERIFY(mark->hasActiveFocus());
        run(window.view, u"alert('still here')"_s);
        QTRY_VERIFY(isAsked(open));
        window.click(mark);
        QTRY_VERIFY(question(open, u"Chromium"_s));
        press(open, Qt::Key_Escape);
        QTRY_VERIFY(mark->hasActiveFocus());
        QVERIFY(isAsked(open));
        window.view->dialogs()->dismiss();
        QTRY_VERIFY(!isAsked(open));
    }

    void about()
    {
        const Open open = openWindow();
        QVERIFY2(open, qPrintable(m_missing));
        QVERIFY(choose(open, u"About Wakaba"_s));
        QTRY_VERIFY(question(open, u"Chromium"_s));
        QVERIFY(question(open, QString::fromLatin1(qVersion())));
        const Window window(open);
        const auto button = [&](const char *property, const QString &text) {
            return window.itemWith(property, text);
        };
        open->grabWindow();
        window.click(button("text", u"Licenses"_s));
        QTRY_VERIFY(question(open, u"GPL-3.0-or-later"_s));
        open->grabWindow();
        window.click(button("text", u"Brave"_s));
        QTRY_VERIFY(question(open, u"MPL-2.0"_s));
        press(open, Qt::Key_Escape);
        QTRY_VERIFY(!question(open, u"MPL-2.0"_s));
        QTRY_VERIFY(window.view->hasActiveFocus());
    }

    void quitFromAnywhere_data()
    {
        QTest::addColumn<QString>("place");
        for (const char *place : {"page", "field in the page", "address", "source", "menu",
                                  "menu of the page", "about"})
            QTest::newRow(place) << QString::fromLatin1(place);
    }
    void quitFromAnywhere()
    {
        QFETCH(QString, place);
        const Open other = openWindow();
        const Open open = openWindow();
        QVERIFY2(other && open, qPrintable(m_missing));
        QVERIFY2(use(open), qPrintable(m_missing));
        if (place == u"source") {
            const QString reason = initialSourceLayoutReason(open->size());
            if (!reason.isEmpty())
                QSKIP(qPrintable(reason));
        }
        const Window window(open);
        QTRY_VERIFY_WITH_TIMEOUT(window.source() && window.source()->rowCount() > 5, patience);
        if (place == u"field in the page") {
            QTest::mouseClick(open, Qt::LeftButton, {}, window.place(150, 210));
            QTRY_VERIFY(window.view->inputMethodQuery(Qt::ImEnabled).toBool());
        } else if (place == u"address") {
            window.click(findItem(open->contentItem(), [](QQuickItem *item) {
                return item->inherits("QQuickTextField");
            }));
            QVERIFY(!window.view->hasActiveFocus());
        } else if (place == u"source") {
            QQuickItem *source = window.itemWith("objectName", u"sourceLines"_s);
            QVERIFY(source);
            source->forceActiveFocus();
            QVERIFY(source->hasActiveFocus());
            QVERIFY(!window.view->hasActiveFocus());
        } else if (place == u"menu") {
            QVERIFY(openMenu(open));
        } else if (place == u"menu of the page") {
            QVERIFY(window.openMenu(60, 90));
        } else if (place == u"about") {
            QVERIFY(choose(open, u"About Wakaba"_s));
            QTRY_VERIFY(question(open, u"Chromium"_s));
        }
        quit(open);
        QVERIFY2(comes("the end", [&] { return m_allClosed->size() == 1; }), qPrintable(m_missing));
        QTRY_VERIFY(!open && !other);
    }

    void quitFromTheMenu()
    {
        QVERIFY2(openWindow(), qPrintable(m_missing));
        const Open open = openWindow();
        QVERIFY2(open, qPrintable(m_missing));
        QVERIFY2(use(open), qPrintable(m_missing));
        QVERIFY(choose(open, u"Quit"_s));
        QVERIFY2(comes("the end", [&] { return m_allClosed->size() == 1; }), qPrintable(m_missing));
        QCOMPARE(count(), 0);
    }

    // AXIOMS 3: only a choice is kept, never that somebody was here.
    void browsingStoresNoSettings()
    {
        const QTemporaryDir folder;
        const auto files = [&] {
            return QDir(folder.path())
                    .entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
        };
        m_windows = std::make_unique<BrowserWindows>(&m_engine, folder.path());
        m_allClosed = std::make_unique<QSignalSpy>(m_windows.get(), &BrowserWindows::allClosed);
        const Open plain = openWindow();
        const Open guest = openWindow(u"dialogs.html"_s, u"Dialogs"_s, true);
        QVERIFY2(plain && guest, qPrintable(m_missing));
        // Hiding the source from the menu is for this window.
        QVERIFY2(use(guest), qPrintable(m_missing));
        QVERIFY(choose(guest, hideSource));
        QVERIFY(m_windows->computer()->showSource());
        m_windows->quit();
        QVERIFY2(comes("the end", [&] { return m_allClosed->size() == 1; }), qPrintable(m_missing));
        QCOMPARE(files(), QStringList());
        m_windows->computer()->pickGuestIcon(u"bunny"_s);
        QCOMPARE(files(), QStringList{u"settings.json"_s});
    }

    // Each window that has something to ask does, one after the other.
    void cancelThenQuitAgain_data()
    {
        QTest::addColumn<bool>("asks");
        QTest::newRow("page asks") << true;
        QTest::newRow("page does not ask") << false;
    }

    void cancelThenQuitAgain()
    {
        QFETCH(bool, asks);
        const Open first = asks ? openAsking() : openWindow();
        const Open second = openAsking();
        QVERIFY(first && second);
        QVERIFY(use(first));
        m_windows->quit();
        if (asks) {
            QTRY_COMPARE_WITH_TIMEOUT(Window(first).view->dialogs()->kind(), Kind::Close, patience);
            QVERIFY(Window(first).press(u"Close"_s));
        }
        QTRY_COMPARE_WITH_TIMEOUT(Window(second).view->dialogs()->kind(), Kind::Close, patience);
        QVERIFY(first->isVisible());
        QVERIFY(Window(second).press(u"Stay here"_s));
        QTRY_VERIFY(!m_windows->closing()->isAsking());
        QCOMPARE(count(), 2);
        QCOMPARE(m_allClosed->size(), 0);
        QVERIFY(use(first));
        m_windows->quit();
        if (asks) {
            QTRY_COMPARE_WITH_TIMEOUT(Window(first).view->dialogs()->kind(), Kind::Close, patience);
            QVERIFY(Window(first).press(u"Close"_s));
        }
        QTRY_COMPARE_WITH_TIMEOUT(Window(second).view->dialogs()->kind(), Kind::Close, patience);
        QVERIFY(Window(second).press(u"Close"_s));
        QTRY_COMPARE_WITH_TIMEOUT(m_allClosed->size(), 1, patience);
        QCOMPARE(count(), 0);
    }

    void hungPageOnSecondQuitStillUsesTheFallback()
    {
        const Open open = openAsking();
        QVERIFY(open);
        m_windows->quit();
        QTRY_COMPARE_WITH_TIMEOUT(Window(open).view->dialogs()->kind(), Kind::Close, patience);
        QVERIFY(Window(open).press(u"Stay here"_s));
        QTRY_VERIFY(!m_windows->closing()->isAsking());
        run(Window(open).view,
            u"onbeforeunload = () => { say('second attempt hung'); for (;;) {} };"
            "document.title = 'second attempt armed'"_s);
        QTRY_COMPARE(Window(open).view->title(), u"second attempt armed"_s);
        m_windows->quit();
        QTRY_VERIFY_WITH_TIMEOUT(m_server.said().contains(u"second attempt hung"_s), patience);
        QTRY_COMPARE_WITH_TIMEOUT(m_allClosed->size(), 1, patience);
        QCOMPARE(count(), 0);
    }

    void questions_data()
    {
        QTest::addColumn<bool>("guest");
        QTest::newRow("no profile") << false;
        QTest::newRow("guest") << true;
    }
    void questions()
    {
        QFETCH(bool, guest);
        const Open plain = openWindow();
        const Open saving = openSaving(guest);
        const Open asking = openAsking(guest);
        QVERIFY2(plain && saving && asking, qPrintable(m_missing));
        QVERIFY2(use(asking), qPrintable(m_missing));
        quit(asking);
        QVERIFY2(comes("the question", [&] { return isAsked(asking); }), qPrintable(m_missing));
        QVERIFY(question(asking, u"Close this page?"_s));
        QTest::qWait(500);
        QCOMPARE(count(), 3);
        QVERIFY(!isAsked(saving));

        // The keyboard is at the answer that loses nothing; the other one is next to it.
        QCOMPARE(asking->activeFocusItem()->property("text").toString(), u"Stay here"_s);
        press(asking, Qt::Key_Tab);
        press(asking, Qt::Key_Return);
        QVERIFY2(comes("the question", [&] { return isAsked(saving); }), qPrintable(m_missing));
        QVERIFY(asking && asking->isVisible());
        QVERIFY(question(saving, u"Close now?"_s));
        QCOMPARE(m_allClosed->size(), 0);
        QVERIFY(Window(saving).press(u"Close"_s));
        QVERIFY2(comes("the end", [&] { return m_allClosed->size() == 1; }), qPrintable(m_missing));
        QTRY_COMPARE(QDir(m_folder->path())
                             .entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot),
                     QStringList());
    }

    void severalWindowsOfSeveralTabs()
    {
        const Open first = openAsking();
        const Open second = openAsking();
        QVERIFY(first && second);
        QVERIFY(addAskingTab(first));
        QVERIFY(addAskingTab(second));
        auto *firstTabs = first->property("tabs").value<WindowTabs *>();
        auto *secondTabs = second->property("tabs").value<WindowTabs *>();

        for (int round = 0; round < 2; ++round) {
            QVERIFY(use(second));
            quit(second);
            QTRY_VERIFY_WITH_TIMEOUT(isAsked(second), patience);
            const auto active = secondTabs->activeTab();
            QVERIFY(!isAsked(first));
            QVERIFY(Window(second).press(u"Close"_s));
            QTRY_VERIFY_WITH_TIMEOUT(isAsked(second) && secondTabs->activeTab() != active,
                                     patience);
            QVERIFY(!isAsked(first));
            QVERIFY(Window(second).press(u"Close"_s));
            QTRY_VERIFY_WITH_TIMEOUT(isAsked(first), patience);
            QVERIFY(first->isActive());
            QVERIFY(second && second->isVisible());
            QCOMPARE(firstTabs->rowCount(), 2);
            QCOMPARE(secondTabs->rowCount(), 2);
            QVERIFY(Window(first).press(u"Stay here"_s));
            QTRY_VERIFY(!m_windows->closing()->isAsking());
            QCOMPARE(count(), 2);
            QVERIFY(first->isVisible() && second->isVisible());
        }

        // A fresh quit asks all four tabs again, not just the one that refused.
        QVERIFY(use(second));
        quit(second);
        for (const Open &open : {second, first}) {
            for (int tab = 0; tab < 2; ++tab) {
                QTRY_VERIFY_WITH_TIMEOUT(isAsked(open), patience);
                QVERIFY(Window(open).press(u"Close"_s));
                if (tab == 0)
                    QTRY_VERIFY_WITH_TIMEOUT(isAsked(open), patience);
            }
        }
        QTRY_COMPARE_WITH_TIMEOUT(m_allClosed->size(), 1, patience);
    }

    void downloadsLastAndEarlierAgreementsTakenBack_data() { questions_data(); }
    void downloadsLastAndEarlierAgreementsTakenBack()
    {
        QFETCH(bool, guest);
        const Open first = openSaving(guest);
        const Open second = openAsking(guest);
        QVERIFY(first && second);
        run(Window(first).view,
            u"onbeforeunload = event => event.preventDefault(); document.title = 'asks'"_s);
        QVERIFY(isReady(first, u"asks"_s));
        QVERIFY(addAskingTab(first));
        QVERIFY(addAskingTab(second));
        const auto agreeToPages = [&](const Open &open) {
            for (int tab = 0; tab < 2; ++tab) {
                if (!QTest::qWaitFor([&] { return isAsked(open); }, patience)
                    || !question(open, u"Close this page?"_s) || !Window(open).press(u"Close"_s))
                    return false;
            }
            return true;
        };
        // All pages in both windows come before the download in the first one.
        QVERIFY(use(first));
        quit(first);
        QVERIFY(agreeToPages(first));
        QTRY_VERIFY_WITH_TIMEOUT(question(second, u"Close this page?"_s), patience);
        QVERIFY(!question(first, u"Close now?"_s));
        QVERIFY(agreeToPages(second));
        QTRY_VERIFY_WITH_TIMEOUT(question(first, u"Close now?"_s), patience);
        QVERIFY(first->isVisible() && second->isVisible());
        QCOMPARE(m_downloads->saving(), 1);
        QVERIFY(Window(first).press(u"Stay here"_s));
        QTRY_VERIFY(!m_windows->closing()->isAsking());
        QCOMPARE(count(), 2);
        QCOMPARE(m_downloads->saving(), 1);

        // The earlier agreements must all be asked afresh.
        QVERIFY(use(first));
        quit(first);
        QVERIFY(agreeToPages(first));
        QTRY_VERIFY_WITH_TIMEOUT(question(second, u"Close this page?"_s), patience);
        QVERIFY(Window(second).press(u"Stay here"_s));
        QTRY_VERIFY(!m_windows->closing()->isAsking());
        QVERIFY(first->isVisible() && second->isVisible());
        QCOMPARE(m_downloads->saving(), 1);
    }

    // One window has agreed to everything, and another one is still asked about its download.
    void newDownloadTakesBackQuitApproval_data()
    {
        QTest::addColumn<bool>("alreadyAsking");
        QTest::newRow("new offer") << false;
        QTest::newRow("existing offer") << true;
    }
    void newDownloadTakesBackQuitApproval()
    {
        QFETCH(bool, alreadyAsking);
        const Open second = openSaving();
        const Open first = openWindow();
        QVERIFY2(first && second, qPrintable(m_missing));
        DownloadList downloads(QStringList{m_folder->path()});
        QVERIFY(useDownloads(first, &downloads));
        const auto cancelled = std::make_shared<int>(0);
        const auto offer = [&] {
            return downloads.add({
                    .fileName = u"new.bin"_s,
                    .save = [](const QString &folder,
                               const QString &name) -> std::variant<QString, SaveProblem> {
                        return QDir(folder).filePath(name);
                    },
                    .cancel = [cancelled] { ++*cancelled; },
            });
        };
        DownloadList::Id id = 0;
        if (alreadyAsking)
            id = offer();
        QObject *owner = shownOwner(first);
        QVERIFY(owner);
        QSignalSpy ready(owner, SIGNAL(downloadsReady(QString)));
        QSignalSpy withdrawn(owner, SIGNAL(stayed(QString)));
        QSignalSpy stayed(m_windows->closing(), &EntryClosing::stayed);
        QVERIFY(ready.isValid() && withdrawn.isValid());
        QVERIFY(use(first));
        quit(first);
        QTRY_VERIFY_WITH_TIMEOUT(question(second, u"Close now?"_s), patience);
        QVERIFY(m_windows->closing()->isAsking());
        QCOMPARE(ready.size(), 1);
        const QString round = ready.front().front().toString();
        QVERIFY(!round.isEmpty());
        QCOMPARE(withdrawn.size(), 0);
        QCOMPARE(stayed.size(), 0);
        if (!alreadyAsking)
            id = offer();
        downloads.save(id, u"new.bin"_s, 0);
        QCoreApplication::processEvents();
        QCOMPARE(withdrawn.size(), 1);
        QCOMPARE(withdrawn.front().front().toString(), round);
        QCOMPARE(stayed.size(), 1);
        QVERIFY(!m_windows->closing()->isAsking());
        QTRY_VERIFY(!isAsked(second));
        QCOMPARE(downloads.saving(), 1);
        QCOMPARE(m_downloads->saving(), 1);
        QCOMPARE(*cancelled, 0);
        QCOMPARE(count(), 2);
        QVERIFY(first->isVisible() && second->isVisible());

        // A fresh attempt asks about the new download rather than using the old approval.
        QVERIFY(use(first));
        m_windows->quit();
        QTRY_VERIFY_WITH_TIMEOUT(question(first, u"Close now?"_s), patience);
        QVERIFY(!question(second, u"Close now?"_s));
        QVERIFY(Window(first).press(u"Stay here"_s));
        QTRY_VERIFY(!m_windows->closing()->isAsking());
        QCOMPARE(downloads.saving(), 1);
        QCOMPARE(*cancelled, 0);
        // The windows go before the list.
        m_windows.reset();
    }

    void quitCountsAndCancelsHeldPublication()
    {
        QSemaphore entered, release;
        std::atomic_bool firstBlock = true;
        forcePublicationCopy = true;
        const auto unblock = qScopeGuard([&] {
            release.release();
            QThreadPool::globalInstance()->waitForDone();
            forcePublicationCopy = false;
        });
        QTemporaryDir directory;
        m_downloads =
                std::make_unique<DownloadList>(QStringList{directory.path()}, nullptr, [&](qint64) {
                    if (firstBlock.exchange(false)) {
                        entered.release();
                        release.acquire();
                    }
                });
        const Open window = openWindow();
        QVERIFY(window);
        QVERIFY(useDownloads(window, m_downloads.get()));
        auto target = std::get<SaveTarget>(SaveTarget::create(directory.path(), u"copy.bin"_s));
        const QString final = target.path();
        const QString staging = QFileInfo(target.workingPath()).absolutePath();
        QVERIFY(writeFile(target.workingPath(), QByteArray(4'000'000, 'x')));
        const auto id =
                m_downloads->add({.fileName = u"copy.bin"_s,
                                  .save = [final](const QString &, const QString &)
                                          -> std::variant<QString, SaveProblem> { return final; },
                                  .cancel = [] {}});
        m_downloads->save(id, u"copy.bin"_s, 0);
        m_downloads->publish(id, std::move(target));
        QTRY_VERIFY(entered.available() > 0);
        QVERIFY(use(window));
        quit(window);
        QTRY_VERIFY(question(window, u"Close now?"_s));
        QCOMPARE(m_downloads->saving(), 1);
        QVERIFY(Window(window).press(u"Close"_s));
        // It ends without waiting for the file, which must not appear afterwards.
        QTRY_COMPARE(m_allClosed->size(), 1);
        release.release();
        QTRY_VERIFY(!QFileInfo::exists(staging));
        QVERIFY(!QFileInfo::exists(final));
    }

    void ordinaryClosesAndQuitShareOneQuestion()
    {
        const Open first = openAsking();
        const Open second = openAsking();
        QVERIFY(first && second);
        first->close();
        QTRY_VERIFY_WITH_TIMEOUT(isAsked(first), patience);
        second->close();
        QVERIFY(!isAsked(second));
        quit(second);
        QVERIFY(!isAsked(second));
        QVERIFY(Window(first).press(u"Close"_s));
        QTRY_VERIFY_WITH_TIMEOUT(isAsked(second), patience);
        QVERIFY(first && first->isVisible());
        QVERIFY(Window(second).press(u"Stay here"_s));
        QTRY_VERIFY(!m_windows->closing()->isAsking());
        QVERIFY(first->isVisible() && second->isVisible());
    }

    void staying_data()
    {
        QTest::addColumn<bool>("isPage");
        QTest::addColumn<bool>("guest");
        QTest::newRow("page") << true << false;
        QTest::newRow("download") << false << false;
        QTest::newRow("guest page") << true << true;
        QTest::newRow("guest download") << false << true;
    }
    void staying()
    {
        QFETCH(bool, isPage);
        QFETCH(bool, guest);
        const Open other = openWindow();
        const Open asking = isPage ? openAsking(guest) : openSaving(guest);
        QVERIFY2(other && asking, qPrintable(m_missing));
        QVERIFY2(use(asking), qPrintable(m_missing));
        for (int round = 0; round < 2; ++round) {
            quit(asking);
            QVERIFY2(comes("the question", [&] { return isAsked(asking); }), qPrintable(m_missing));
            QVERIFY(m_windows->closing()->isAsking());
            QVERIFY(Window(asking).press(u"Stay here"_s));
            QTRY_VERIFY(!m_windows->closing()->isAsking());
            QTest::qWait(500);
            QCOMPARE(count(), 2);
            QVERIFY(other->isVisible() && asking->isVisible());
        }
        if (!isPage)
            QCOMPARE(m_downloads->saving(), 1);

        // Closing this one alone later is not quitting.
        asking->close();
        QVERIFY2(comes("the question", [&] { return isAsked(asking); }), qPrintable(m_missing));
        QVERIFY(Window(asking).press(u"Close"_s));
        QTRY_VERIFY_WITH_TIMEOUT(!asking, patience);
        QTest::qWait(500);
        QVERIFY(other && other->isVisible());
        QCOMPARE(m_allClosed->size(), 0);
    }

    // Whoever stays gets the whole file, and then nothing is in the way of quitting.
    void fileOfWhoeverStayed()
    {
        const Open saving = openSaving();
        QVERIFY2(saving, qPrintable(m_missing));
        quit(saving);
        QVERIFY2(comes("the question", [&] { return isAsked(saving); }), qPrintable(m_missing));
        QVERIFY(Window(saving).press(u"Stay here"_s));
        QTRY_VERIFY(!m_windows->closing()->isAsking());
        m_files.sendRest();
        const auto isSaved = [&] {
            return m_downloads->data(m_downloads->index(0), DownloadList::PhaseRole)
                    == DownloadList::Saved;
        };
        QVERIFY2(comes("the end of the download", isSaved), qPrintable(m_missing));
        quit(saving);
        QVERIFY2(comes("the end", [&] { return m_allClosed->size() == 1; }), qPrintable(m_missing));
        QCOMPARE(readFile(m_folder->filePath(u"volcano.bin"_s)), fileContent());
    }

    // What a screen reader finds, and what it can do by itself.
    void accessibleMenu()
    {
        const Open open = openWindow();
        QVERIFY2(open, qPrintable(m_missing));
        const QString reason = initialSourceLayoutReason(open->size());
        if (!reason.isEmpty())
            QSKIP(qPrintable(reason));
        QQuickItem *menuButton = Window(open).itemWith("label", u"Menu"_s);
        QVERIFY(menuButton);
        QAccessibleInterface *button = accessible(menuButton);
        QCOMPARE(button->role(), QAccessible::ButtonMenu);
        QCOMPARE(button->text(QAccessible::Name), u"Menu"_s);

        // The keyboard is where it is told to be.
        QVERIFY(openMenu(open));
        for (const QString &text : entries) {
            QAccessibleInterface *entry = accessible(open->activeFocusItem());
            QCOMPARE(entry->role(), QAccessible::MenuItem);
            QCOMPARE(entry->text(QAccessible::Name), text);
            QVERIFY(entry->state().focused);
            QCOMPARE(entry->parent()->role(), QAccessible::PopupMenu);
            QCOMPARE(entry->text(QAccessible::Description),
                     text == u"Quit"                 ? u"Ctrl+Q"_s
                             : text == u"New tab"    ? u"Ctrl+T"_s
                             : text == u"New window" ? u"Ctrl+N"_s
                             : text == u"Find in page" ? u"Ctrl+F"_s
                                                     : QString());
            press(open, Qt::Key_Down);
        }
        press(open, Qt::Key_Escape);
        QTRY_VERIFY(menuTexts(open).isEmpty());

        // Without any key.
        QVERIFY(pressAccessible(menuButton));
        QTRY_COMPARE(menuTexts(open), entries);
        QVERIFY(pressAccessible(Window(open).itemWith("text", u"About Wakaba"_s)));
        QTRY_VERIFY(question(open, u"Chromium"_s));
        QTRY_COMPARE(accessible(open->activeFocusItem())->text(QAccessible::Name), u"Close"_s);
        QVERIFY(pressAccessible(Window(open).itemWith("text", u"Licenses"_s)));
        QTRY_VERIFY(question(open, u"GPL-3.0-or-later"_s));
        QVERIFY(pressAccessible(Window(open).itemWith("text", u"Brave"_s)));
        QTRY_VERIFY(question(open, u"MPL-2.0"_s));
    }
};

WAKABA_BROWSER_TEST_MAIN(TestQuitting)
#include "tst_quitting.moc"
