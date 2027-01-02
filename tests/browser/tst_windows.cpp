// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// What a kid can count on when several places are open in several windows, with all of it
// real: windows, pages and profiles.

#include "pageinuse.h"
#include "programfortests.h"

#include "idtext.h"
#include "profilesettingseditor.h"
#include "siterecordsmodel.h"
#include "testfiles.h"

#include <QAccessible>
#include <QAccessibleAnnouncementEvent>
#include <QDirIterator>
#include <QJsonDocument>

#include <optional>

using namespace wakaba;
using namespace Qt::StringLiterals;
using State = ProfileSession::State;
using Kind = PageDialogs::Kind;

namespace {

bool hasText(const BrowserWindow *window, const QString &text)
{
    return QTest::qWaitFor([&] { return Window(window->window()).itemWith("text", text); },
                           patience);
}

QString addressText(const BrowserWindow *window)
{
    const QQuickItem *field = findItem(window->window()->contentItem(), [](QQuickItem *item) {
        return item->inherits("QQuickTextField");
    });
    return field ? field->property("text").toString() : QString();
}

// The names in the bar that are open or closed locks, or have none.
QStringList bar(const BrowserWindow *window)
{
    QStringList names;
    findItem(window->window()->contentItem(), [&](QQuickItem *item) {
        if (item->property("passwordProfile").isValid()) {
            names << item->property("handle").toString()
                            + (item->property("secured").toBool() ? u" locked"_s : QString());
        }
        return false;
    });
    return names;
}

// The same without Guest and No profile, which are always there.
QStringList places(const BrowserWindow *window)
{
    QStringList names = bar(window);
    names.removeAll(u"Guest"_s);
    names.removeAll(u"No profile"_s);
    return names;
}

bool isSourceShown(const BrowserWindow *window)
{
    return Window(window->window()).itemWith("objectName", u"sourceLines"_s);
}

} // namespace

class TestWindows : public QObject
{
    Q_OBJECT

public:
    explicit TestWindows(Engine &engine) : m_engine(engine) { }

private:
    // A window where this profile is open, with a page that has something of its own.
    BrowserWindow *openProfile(const QUuid &id)
    {
        BrowserWindow *window = m_program->windows->open(EntryKind::Profile, id);
        return Program::isShown(window) && Program::unlock(window)
                        && m_program->open(window, u"strict.html"_s, u"Strict"_s)
                ? window
                : nullptr;
    }
    // Another one for the same place.
    BrowserWindow *openAnother(BrowserWindow *window)
    {
        if (!Program::use(window))
            return nullptr;
        const auto before = m_program->windows->windows().size();
        QTest::keyClick(window->window(), Qt::Key_N, Qt::ControlModifier);
        if (!QTest::qWaitFor([&] { return m_program->windows->windows().size() == before + 1; }))
            return nullptr;
        BrowserWindow *opened = m_program->windows->windows().last();
        return Program::isShown(opened) ? opened : nullptr;
    }
    QString server(const QString &page) const { return m_program->server.address(page).toString(); }
    StartAddress linkIn(const QString &place, const QString &page, qint64 started = 0) const
    {
        StartAddress start = startAddress({server(page)});
        start.place = place;
        start.started = started;
        return start;
    }
    bool ask(const BrowserWindow *window, const QString &title = u"asks"_s)
    {
        PageView *view = Program::pageOf(window);
        run(view,
            u"onbeforeunload = event => event.preventDefault(); document.title = '%1'"_s.arg(
                    title));
        return waitFor([&] { return view->title() == title; });
    }
    // The cookies of the page that is shown, and one more afterwards.
    std::optional<QString> cookies(const BrowserWindow *window, const QString &added = {})
    {
        if (!m_program->open(window, u"strict.html"_s, u"Strict"_s))
            return std::nullopt;
        PageView *view = Program::pageOf(window);
        run(view,
            u"document.title = 'has ' + document.cookie;"
            "if ('%1') document.cookie = '%1; path=/'"_s.arg(added));
        if (!waitFor([&] { return view->title().startsWith(u"has"); }))
            return std::nullopt;
        // The server sets one, too, in every context.
        return view->title().sliced(3).remove(u"fromserver=1"_s).remove(u';').trimmed();
    }

    // The page with links, which has something of its own that a new page wouldn't have.
    bool showLinks(const BrowserWindow *window)
    {
        if (!m_program->open(window, u"strict.html"_s, u"Strict"_s))
            return false;
        run(Program::pageOf(window), u"document.cookie = 'stone=lava; path=/'"_s);
        if (!m_program->open(window, u"links.html"_s, u"Links"_s))
            return false;
        PageView *view = Program::pageOf(window);
        run(view, u"document.title = 'Links of mine'"_s);
        m_program->server.clear();
        return waitFor([&] { return view->title() == u"Links of mine"; });
    }
    static bool areLinksThere(const PageView *view)
    {
        return view && view->title() == u"Links of mine" && !view->isLoading();
    }
    static bool openLinkMenu(const BrowserWindow *window, int y = 95)
    {
        return Program::use(window) && Window(window->window()).openMenu(40, y);
    }
    // As the kid does it: the entries change while the menu is open.
    static bool chooseWithAlt(const BrowserWindow *window, const QString &before,
                              const QString &text)
    {
        const Window shown(window->window());
        const QQuickItem *entry = shown.menuEntry(before);
        if (!entry)
            return false;
        QTest::keyPress(window->window(), Qt::Key_Alt);
        const bool changed = shown.menuEntry(text) == entry;
        if (changed)
            QTest::mouseClick(window->window(), Qt::LeftButton, Qt::AltModifier,
                              entry->mapToScene(entry->boundingRect().center()).toPoint());
        QTest::keyRelease(window->window(), Qt::Key_Alt);
        return changed;
    }
    // Whether this page is the one of the link, and nobody was told how the kid got there.
    bool hasArrived(const PageView *view, const QString &cookies = {})
    {
        const auto isThere = [&] {
            return view->title() == u"Arrived from [], opener null" && !view->isLoading();
        };
        if (!view || !waitFor(isThere)) {
            qWarning() << "The page is" << (view ? view->title() : u"not there"_s);
            return false;
        }
        const QStringList asked = m_program->server.requests();
        const bool isRight = view->shownAddress().endsWith(u"/arrived.html?by=link")
                && asked == QStringList{u"/arrived.html "_s + cookies}
                && m_program->server.referrers() == QStringList{QString()};
        if (!isRight)
            qWarning() << view->shownAddress() << asked << m_program->server.referrers();
        return isRight;
    }
    // In the list of the menu that is open.
    static bool openInPlace(const BrowserWindow *window, const QString &name, bool inNewWindow)
    {
        const Window shown(window->window());
        const QQuickItem *entry = shown.placeEntry(u"Open in profile..."_s, name);
        if (!entry)
            return false;
        if (inNewWindow)
            QTest::keyPress(window->window(), Qt::Key_Alt);
        const bool isTold = shown.menuEntry(inNewWindow ? u"New window in profile..."_s
                                                        : u"Open in profile..."_s);
        QTest::mouseClick(window->window(), Qt::LeftButton,
                          inNewWindow ? Qt::AltModifier : Qt::NoModifier,
                          entry->mapToScene(entry->boundingRect().center()).toPoint());
        if (inNewWindow)
            QTest::keyRelease(window->window(), Qt::Key_Alt);
        return isTold;
    }
    // Whether a file of the program has this in it.
    bool isWrittenDown(const QByteArray &text) const
    {
        QDirIterator files(m_program->folder.path(), QDir::Files | QDir::Hidden,
                           QDirIterator::Subdirectories);
        while (files.hasNext()) {
            if (readFile(files.next()).contains(text))
                return true;
        }
        return false;
    }
    static QQuickItem *field(const BrowserWindow *window, const QString &label)
    {
        return findItem(window->window()->contentItem(), [&](QQuickItem *item) {
            return item->inherits("QQuickTextField") && item->property("label") == label;
        });
    }
    // Answers the question about deleting a profile. Nothing but the button does it.
    bool confirmDeletion(const BrowserWindow *window, const QString &handle)
    {
        const auto profiles = [this] {
            return m_program->windows->sessions()->registry().profiles();
        };
        const auto before = profiles();
        const QString label = u"Type %1 to confirm"_s.arg(handle);
        if (!Program::pressControl(window, u"Delete profile"_s)
            || !waitFor([&] { return field(window, label); }))
            return false;
        const QString final = u"Delete %1 for good"_s.arg(handle);
        const Window shown(window->window());
        for (const QString &typed : {handle.first(1), handle}) {
            QTest::keyClick(window->window(), Qt::Key_A, Qt::ControlModifier);
            typeInto(field(window, label), typed);
            QTest::keyClick(window->window(), Qt::Key_Return);
            QTest::qWait(50);
            const QQuickItem *button = shown.button(final);
            if (!button || button->isEnabled() != (typed == handle) || profiles() != before)
                return false;
        }
        window->window()->grabWindow();
        shown.click(shown.button(final));
        return true;
    }
    BrowserWindow *openPlace(EntryKind kind)
    {
        if (kind == EntryKind::Profile)
            return openProfile(m_home);
        BrowserWindow *window = m_program->windows->open(kind);
        return Program::isShown(window) ? window : nullptr;
    }

    Engine &m_engine;
    std::unique_ptr<Program> m_program;
    QUuid m_home;
    QUuid m_school;

private slots:
    void init()
    {
        QTest::failOnWarning(
                QRegularExpression(u".*(TypeError|No such signal|ReferenceError).*"_s));
        m_program = std::make_unique<Program>(m_engine);
        m_home = m_program->addProfile(u"home"_s, u"home"_s);
        m_school = m_program->addProfile(u"school"_s);
        QVERIFY(!m_home.isNull() && !m_school.isNull());
    }
    void cleanup()
    {
        m_program.reset();
        QTRY_VERIFY_WITH_TIMEOUT(pageProcesses().size() <= 1, patience);
    }

    // Line 1. In the second row another window has the same profiles and does something else.
    void switchingKeepsEverything_data()
    {
        QTest::addColumn<bool>("two");
        QTest::newRow("one window") << false;
        QTest::newRow("two windows") << true;
    }

    void switchingKeepsEverything()
    {
        QFETCH(bool, two);
        Program &p = *m_program;
        BrowserWindow *window = openProfile(m_home);
        QVERIFY(window);
        Program::tabsOf(window)->add();
        QVERIFY(p.open(window, u"volcano.html"_s, u"Volcanoes"_s));
        const QPointer<PageView> page = Program::pageOf(window);
        // Something typed, and nowhere sent.
        QTest::keyClick(window->window(), Qt::Key_L, Qt::ControlModifier);
        for (const char letter : "lava lak")
            if (letter)
                QTest::keyClick(window->window(), letter);
        QCOMPARE(addressText(window), u"lava lak"_s);

        QVERIFY(Program::choose(window, u"school"_s));
        QVERIFY(Program::unlock(window));
        QVERIFY(p.isUnlocked(m_home));
        const QPointer<PageView> other = Program::pageOf(window);
        QVERIFY(other != page);
        QCOMPARE(Program::tabsOf(window)->rowCount(), 1);
        BrowserWindow *second = nullptr;
        if (two) {
            QVERIFY((second = openAnother(window)));
            QVERIFY(Program::choose(second, u"home"_s));
            QTRY_COMPARE(second->entries()->profile(), m_home);
            // Tabs are not shared, only what the profile remembers.
            QCOMPARE(Program::tabsOf(second)->rowCount(), 1);
            QVERIFY(Program::hasNewTab(second));
        }
        QVERIFY(Program::choose(window, u"No profile"_s));
        QVERIFY(Program::choose(window, u"home"_s));
        QTRY_COMPARE(Program::pageOf(window), page.data());
        QVERIFY(passwordInputs(window->window()).isEmpty());
        QCOMPARE(Program::tabsOf(window)->rowCount(), 2);
        QCOMPARE(page->title(), u"Volcanoes"_s);
        QCOMPARE(addressText(window), u"lava lak"_s);
        QVERIFY(Program::choose(window, u"school"_s));
        QTRY_COMPARE(Program::pageOf(window), other.data());
        QVERIFY(p.isUnlocked(m_home) && p.isUnlocked(m_school));
        if (second)
            QCOMPARE(second->entries()->profile(), m_home);
    }

    // Line 2.
    void unlockedProfileOpensInAnotherWindow()
    {
        Program &p = *m_program;
        BrowserWindow *first = openProfile(m_home);
        QVERIFY(first);
        QCOMPARE(cookies(first, u"stone=lava"_s), QString());
        BrowserWindow *second = p.windows->open();
        QVERIFY(Program::isShown(second));
        QCOMPARE(bar(second), QStringList({u"home"_s, u"school locked"_s, u"No profile"_s}));
        QVERIFY(Program::choose(second, u"home"_s));
        QTRY_VERIFY(second->entries()->profile() == m_home && Program::pageOf(second));
        QVERIFY(passwordInputs(second->window()).isEmpty());
        QCOMPARE(Program::tabsOf(second)->rowCount(), 1);
        QVERIFY(Program::hasNewTab(second));
        QCOMPARE(cookies(second), u"stone=lava"_s);
    }

    // A lock page in two windows: unlocked in one, it opens in both, and a wrong password is
    // only said where it was typed.
    void lockPagesInTwoWindows()
    {
        Program &p = *m_program;
        BrowserWindow *first = p.windows->open(EntryKind::Profile, m_home);
        BrowserWindow *second = p.windows->open(EntryKind::Profile, m_home);
        QVERIFY(Program::isShown(first) && Program::isShown(second));
        const QString wrong = u"Wrong password. You can try as often as you like."_s;
        QTRY_COMPARE(passwordInputs(first->window()).size(), 1);
        QVERIFY(Program::use(first));
        QVERIFY(submitUnlock(first->window(), u"wrong"_s));
        QVERIFY(waitFor([&] { return Window(first->window()).itemWith("text", wrong); }));
        QVERIFY(!Window(second->window()).itemWith("text", wrong));
        QVERIFY(Program::unlock(first));
        QTRY_VERIFY(Program::pageOf(second));
        QVERIFY(passwordInputs(second->window()).isEmpty());
    }

    // Line 3.
    void closingAProfile_data() { switchingKeepsEverything_data(); }
    void closingAProfile()
    {
        QFETCH(bool, two);
        Program &p = *m_program;
        BrowserWindow *window = openProfile(m_home);
        QVERIFY(window);
        BrowserWindow *second = two ? openAnother(window) : nullptr;
        QCOMPARE(second != nullptr, two);
        const QPointer<PageView> page = Program::pageOf(window);
        QVERIFY(ask(window));
        QVERIFY(Program::press(window, u"Close home"_s));
        QTRY_COMPARE_WITH_TIMEOUT(page->dialogs()->kind(), Kind::Close, patience);
        QVERIFY(Window(window->window()).press(u"Stay here"_s));
        QTRY_VERIFY(!p.windows->closing()->isAsking());
        QCOMPARE(Program::pageOf(window), page.data());
        QVERIFY(p.isUnlocked(m_home));

        QVERIFY(Program::press(window, u"Close home"_s));
        QTRY_COMPARE_WITH_TIMEOUT(page->dialogs()->kind(), Kind::Close, patience);
        QVERIFY(Window(window->window()).press(u"Close"_s));
        // The window goes on with No profile, and the place in the bar is still there.
        QTRY_COMPARE(window->entries()->kind(), WindowEntries::NoProfile);
        QTRY_VERIFY(!page);
        QVERIFY(window->window()->isVisible());
        QVERIFY(Program::hasNewTab(window));
        if (second) {
            QTest::qWait(500);
            QVERIFY(p.isUnlocked(m_home));
            QVERIFY(bar(window).contains(u"home"_s));
            QVERIFY(p.open(second, u"volcano.html"_s, u"Volcanoes"_s));
            QVERIFY(Program::press(second, u"Close home"_s));
        }
        QVERIFY(p.becomesLocked(m_home));
        QTRY_VERIFY(bar(window).contains(u"home locked"_s));
        QVERIFY(Program::choose(window, u"home"_s));
        QVERIFY(hasText(window, u"You locked it"_s));
    }

    // Two windows, tabs in both, and one of them asks when it is closed. Nobody asks here.
    void deletingAProfile()
    {
        Program &p = *m_program;
        BrowserWindow *window = openProfile(m_home);
        QVERIFY(window);
        BrowserWindow *second = openAnother(window);
        QVERIFY(second);
        QVERIFY(p.open(second, u"volcano.html"_s, u"Volcanoes"_s));
        QVERIFY(ask(second));
        QVERIFY(Program::press(second, u"Settings"_s));
        const QStringList left{u"school locked"_s};
        const QString folder = p.windows->sessions()->registry().folderOf(m_home);
        QVERIFY(QDir(folder).exists());

        QVERIFY(Program::press(window, u"Settings"_s));
        QVERIFY(confirmDeletion(window, u"home"_s));
        QTRY_VERIFY_WITH_TIMEOUT(places(window) == left, Program::profilePatience);
        for (const BrowserWindow *shown : {window, second}) {
            QCOMPARE(shown->entries()->kind(), WindowEntries::NoProfile);
            QTRY_VERIFY(Program::hasNewTab(shown));
            QCOMPARE(places(shown), left);
            QVERIFY(!Window(shown->window()).itemWith("text", u"Profile settings"_s));
        }
        QVERIFY(!QDir(folder).exists());
        QVERIFY(!isWrittenDown("home"));
        // The engine writes nothing there later, and the next start knows nothing of it.
        QTest::qWait(1500);
        QVERIFY(!QDir(folder).exists());
        p.start();
        QCOMPARE(p.windows->sessions()->registry().profiles().size(), 1);
    }

    // Its password is forgotten: nobody needs it for that.
    void deletingALockedProfile()
    {
        Program &p = *m_program;
        BrowserWindow *window = p.windows->open(EntryKind::Profile, m_home);
        QVERIFY(Program::isShown(window));
        BrowserWindow *other =
                p.windows->openLink(EntryKind::Profile, m_home, QUrl(server(u"volcano.html"_s)));
        QVERIFY(Program::isShown(other));
        p.server.clear();
        const QStringList left{u"school locked"_s};
        const QString folder = p.windows->sessions()->registry().folderOf(m_home);
        QVERIFY(Program::pressControl(window, u"Forgot your password?"_s));
        QVERIFY(confirmDeletion(window, u"home"_s));
        QTRY_VERIFY_WITH_TIMEOUT(places(window) == left, Program::profilePatience);
        QCOMPARE(window->entries()->kind(), WindowEntries::NoProfile);
        QCOMPARE(other->entries()->kind(), WindowEntries::NoProfile);
        QVERIFY(!QDir(folder).exists());
        QCOMPARE(p.server.requests(), QStringList());
    }

    void renamingAProfile()
    {
        Program &p = *m_program;
        BrowserWindow *window = openProfile(m_home);
        QVERIFY(window);
        BrowserWindow *second = openAnother(window);
        QVERIFY(second);
        const PageView *page = Program::pageOf(window);
        QVERIFY(Program::press(window, u"Settings"_s));
        QTRY_VERIFY(Program::control(window, u"Change handle"_s));
        QCOMPARE(Program::control(window, u"Change password"_s) != nullptr,
                 m_engine.profiles()->canChangePassword());
        QVERIFY(Program::pressControl(window, u"Change handle"_s));
        QTRY_VERIFY(field(window, u"New handle"_s));
        QQuickItem *input = field(window, u"New handle"_s);
        QCOMPARE(input->property("text").toString(), u"home"_s);
        QTest::keyClick(window->window(), Qt::Key_A, Qt::ControlModifier);
        typeInto(input, u"School"_s);
        QTest::keyClick(window->window(), Qt::Key_Return);
        QCOMPARE(places(window), QStringList({u"home"_s, u"school locked"_s}));
        QTest::keyClick(window->window(), Qt::Key_A, Qt::ControlModifier);
        typeInto(input, u"den"_s);
        QTest::keyClick(window->window(), Qt::Key_Return);
        for (const BrowserWindow *shown : {window, second})
            QTRY_COMPARE(places(shown), QStringList({u"den"_s, u"school locked"_s}));
        QTRY_VERIFY(!field(window, u"New handle"_s));
        QVERIFY(hasText(window, u"Profile settings"_s));
        QVERIFY(p.isUnlocked(m_home));
        QCOMPARE(Program::pageOf(window), page);
        QCOMPARE(window->entries()->profile(), m_home);
    }

    // Line 4.
    void closingGuest_data() { switchingKeepsEverything_data(); }
    void closingGuest()
    {
        QFETCH(bool, two);
        Program &p = *m_program;
        BrowserWindow *window = p.windows->open(EntryKind::Guest);
        QVERIFY(Program::isShown(window));
        QCOMPARE(cookies(window, u"stone=lava"_s), QString());
        BrowserWindow *second = two ? openAnother(window) : nullptr;
        QCOMPARE(second != nullptr, two);
        if (second) {
            // A session of its own.
            QCOMPARE(second->entries()->kind(), WindowEntries::Guest);
            QCOMPARE(cookies(second, u"stone=ash"_s), QString());
        }
        QVERIFY(Program::choose(window, u"No profile"_s));
        QVERIFY(!Window(window->window()).itemWith("label", u"Close Guest"_s));
        QVERIFY(Program::choose(window, u"Guest"_s));
        QCOMPARE(cookies(window), u"stone=lava"_s);
        const QPointer<BrowsingContext> context = Program::pageOf(window)->context();
        QVERIFY(Program::press(window, u"Close Guest"_s));
        QTRY_COMPARE(window->entries()->kind(), WindowEntries::NoProfile);
        QTRY_VERIFY(!context);
        QVERIFY(Program::choose(window, u"Guest"_s));
        QCOMPARE(cookies(window), QString());
        if (second)
            QCOMPARE(cookies(second), u"stone=ash"_s);
    }

    // Lines 5 and 6.
    void closingWindows()
    {
        Program &p = *m_program;
        BrowserWindow *first = openProfile(m_home);
        QVERIFY(first);
        BrowserWindow *second = openAnother(first);
        QVERIFY(second);
        QVERIFY(Program::choose(first, u"school"_s));
        QVERIFY(Program::unlock(first));
        QVERIFY(Program::choose(first, u"Guest"_s));
        QTRY_COMPARE(first->entries()->rowCount(), 4);
        const QPointer<BrowsingContext> guest = Program::pageOf(first)->context();
        const QPointer<QQuickWindow> closing = first->window();
        State schoolThen = State::Unlocked;
        connect(closing, &QWindow::visibleChanged, this, [&] { schoolThen = p.state(m_school); });
        QVERIFY(!closing->close());
        QTRY_VERIFY_WITH_TIMEOUT(!closing, Program::profilePatience);
        // It didn't go before what only it had open was locked.
        QCOMPARE(schoolThen, State::Locked);
        QTRY_VERIFY(!guest);
        QVERIFY(p.isUnlocked(m_home));
        QCOMPARE(p.windows->windows(), QList<BrowserWindow *>{second});
        QCOMPARE(p.allClosed->size(), 0);
        QVERIFY(p.open(second, u"volcano.html"_s, u"Volcanoes"_s));

        const QPointer<QQuickWindow> last = second->window();
        QVERIFY(!last->close());
        QTRY_COMPARE_WITH_TIMEOUT(p.allClosed->size(), 1, Program::profilePatience);
        QCOMPARE(p.state(m_home), State::Locked);
        QTRY_VERIFY(!last);
    }

    // Line 6. All pages in all windows are asked, wherever they are, and then all of it ends.
    void quitting()
    {
        Program &p = *m_program;
        BrowserWindow *first = openProfile(m_home);
        QVERIFY(first);
        QVERIFY(ask(first));
        const QPointer<PageView> hidden = Program::pageOf(first);
        BrowserWindow *second = openAnother(first);
        QVERIFY(second);
        QVERIFY(p.open(second, u"strict.html"_s, u"Strict"_s));
        QVERIFY(ask(second));
        // The one that asks is not to be seen: something else is selected, and the settings
        // are shown.
        QVERIFY(Program::choose(first, u"No profile"_s));
        QVERIFY(Program::press(first, u"Settings"_s));
        QVERIFY(Program::use(second));
        QTest::keyPress(second->window(), Qt::Key_Q, Qt::ControlModifier);
        QTRY_COMPARE_WITH_TIMEOUT(Program::pageOf(second)->dialogs()->kind(), Kind::Close,
                                  patience);
        QCOMPARE(hidden->dialogs()->kind(), Kind::None);
        QVERIFY(Window(second->window()).press(u"Close"_s));
        QTRY_COMPARE_WITH_TIMEOUT(hidden->dialogs()->kind(), Kind::Close, patience);
        QTRY_COMPARE(Program::pageOf(first), hidden.data());
        // A Wayland desktop decides by itself what comes to the front.
        if (QGuiApplication::platformName() == u"xcb")
            QTRY_VERIFY(first->window()->isActive());
        QVERIFY(Window(first->window()).press(u"Stay here"_s));
        QTRY_VERIFY(!p.windows->closing()->isAsking());
        QCOMPARE(p.windows->windows().size(), 2);
        QVERIFY(p.isUnlocked(m_home));
        QVERIFY(Program::pageOf(second));

        p.windows->quit();
        for (BrowserWindow *window : {first, second}) {
            QTRY_COMPARE_WITH_TIMEOUT(Program::pageOf(window)->dialogs()->kind(), Kind::Close,
                                      patience);
            QVERIFY(Window(window->window()).press(u"Close"_s));
        }
        QTRY_COMPARE_WITH_TIMEOUT(p.allClosed->size(), 1, Program::profilePatience);
        QVERIFY(p.windows->sessions()->allLocked());
    }

    // A question must be seen, wherever its window is.
    void questionBringsItsWindowBack()
    {
        Program &p = *m_program;
        BrowserWindow *window = p.windows->open();
        QVERIFY(Program::isShown(window));
        QVERIFY(p.open(window, u"strict.html"_s, u"Strict"_s));
        QVERIFY(ask(window));
        window->window()->setWindowStates(Qt::WindowMinimized);
        QVERIFY(window->window()->windowStates() & Qt::WindowMinimized);
        p.windows->quit();
        QTRY_COMPARE_WITH_TIMEOUT(Program::pageOf(window)->dialogs()->kind(), Kind::Close,
                                  patience);
        QTRY_VERIFY(!(window->window()->windowStates() & Qt::WindowMinimized));
        // Behind something else again, and wanted once more.
        window->window()->setWindowStates(Qt::WindowMinimized);
        p.windows->quit();
        QTRY_VERIFY(!(window->window()->windowStates() & Qt::WindowMinimized));
        QVERIFY(Window(window->window()).press(u"Stay here"_s));
        QTRY_VERIFY(!p.windows->closing()->isAsking());
    }

    // Line 7.
    void lockAll()
    {
        Program &p = *m_program;
        BrowserWindow *first = openProfile(m_home);
        QVERIFY(first);
        BrowserWindow *second = openAnother(first);
        QVERIFY(second);
        QVERIFY(Program::choose(first, u"school"_s));
        QVERIFY(Program::unlock(first));
        BrowserWindow *third = p.windows->open(EntryKind::Guest);
        QVERIFY(Program::isShown(third));
        const QPointer<PageView> guest = Program::pageOf(third);
        QVERIFY(Program::press(third, u"Lock all"_s));
        QVERIFY(p.becomesLocked(m_home) && p.becomesLocked(m_school));
        // Each window stays where it was, and its lock page says why.
        QCOMPARE(first->entries()->profile(), m_school);
        QCOMPARE(second->entries()->profile(), m_home);
        for (const BrowserWindow *window : {first, second}) {
            QVERIFY(!Program::pageOf(window));
            QVERIFY(hasText(window, u"You locked it"_s));
            QCOMPARE(passwordInputs(window->window()).size(), 1);
        }
        QCOMPARE(Program::pageOf(third), guest.data());
        auto *lockAll = Window(third->window()).itemWith("label", u"Lock all"_s);
        QVERIFY(lockAll);
        QTRY_VERIFY(!lockAll->isEnabled());
    }

    // Line 8.
    void lockedByTheComputer()
    {
        Program &p = *m_program;
        BrowserWindow *first = openProfile(m_home);
        QVERIFY(first);
        BrowserWindow *second = openAnother(first);
        QVERIFY(second);
        QVERIFY(ask(first));
        QVERIFY(p.windows->sessions()->session(m_home)->lock(ProfileSession::LockReason::Sleep));
        // At once, and without a question.
        QVERIFY(!Program::pageOf(first) && !Program::pageOf(second));
        QVERIFY(p.becomesLocked(m_home));
        for (const BrowserWindow *window : {first, second})
            QVERIFY(hasText(window, u"Locked when the computer went to sleep"_s));
    }

    // However a place ends, nothing in the windows still has a text, a title or an address of
    // its page.
    void nothingOfAPlaceStays_data()
    {
        QTest::addColumn<QString>("how");
        QTest::newRow("profile closed") << u"close"_s;
        QTest::newRow("all locked") << u"lock all"_s;
        QTest::newRow("locked by the screen") << u"screen"_s;
        QTest::newRow("locked while a page asks") << u"asking"_s;
        QTest::newRow("locked behind a lock page") << u"behind"_s;
        QTest::newRow("Guest closed") << u"guest"_s;
        QTest::newRow("one of two windows closed") << u"window"_s;
    }
    void nothingOfAPlaceStays()
    {
        QFETCH(QString, how);
        Program &p = *m_program;
        BrowserWindow *window = how == u"guest" ? openPlace(EntryKind::Guest) : openProfile(m_home);
        QVERIFY(window);
        BrowserWindow *other = how == u"window" ? openAnother(window) : nullptr;
        QCOMPARE(other != nullptr, how == u"window");
        if (how == u"asking") {
            // In a tab that is not shown.
            QVERIFY(p.open(window, u"kolibri.html"_s, u"Kolibri"_s));
            const PageView *asking = Program::pageOf(window);
            run(asking, u"setTimeout(() => confirm('kolibri?'))"_s);
            QTRY_VERIFY(asking->dialogs()->kind() != Kind::None);
            Program::tabsOf(window)->add();
        }
        QVERIFY(p.open(window, u"kolibri.html"_s, u"Kolibri"_s));
        QCOMPARE(usePage(window), QString());
        Holders holders(u"kolibri"_s);
        QVERIFY(holders.in(*p.windows).size() > 10);

        if (how == u"behind") {
            // What was typed in the address row belongs to the other place.
            QTest::keyClick(window->window(), Qt::Key_Escape);
            QVERIFY(Program::choose(window, u"school"_s));
            QTRY_COMPARE(passwordInputs(window->window()).size(), 1);
        }

        QSignalSpy forgotten(p.windows->forgetting(), &Forgetting::forgotten);
        const auto *session = p.windows->sessions()->session(m_home);
        if (how == u"lock all")
            p.windows->closing()->lockAll();
        else if (how == u"screen" || how == u"asking" || how == u"behind")
            QVERIFY(p.windows->sessions()->session(m_home)->lock(
                    ProfileSession::LockReason::ScreenLock));
        else if (how == u"window")
            window->window()->close();
        else
            p.windows->closing()->closeEntry(window->entries()->selectedEntry());
        QTRY_COMPARE_WITH_TIMEOUT(p.windows->windows().size(), 1, patience);
        QTRY_VERIFY_WITH_TIMEOUT(!forgotten.isEmpty(), patience);
        const QStringList left = holders.in(*p.windows);
        QVERIFY2(left.isEmpty(), qPrintable(left.join(u'\n')));
        if (other)
            QVERIFY(session->state() == State::Unlocked);
    }

    // The settings are emptied when their profile is locked. A screen reader doesn't say then
    // that any site can open.
    void lockingSaysNothingAboutTheSites()
    {
        Program &p = *m_program;
        BrowserWindow *window = openProfile(m_home);
        QVERIFY(window);
        QVERIFY(Program::openSettingsOf(window, u"Sites for home"_s));
        const auto field = [&] {
            return Window(window->window()).itemWith("label", u"Site to allow"_s);
        };
        QTRY_VERIFY(field());
        static QStringList said;
        said.clear();
        QAccessible::setActive(true);
        const auto before = QAccessible::installUpdateHandler([](QAccessibleEvent *event) {
            if (event->type() == QAccessible::Announcement)
                said << static_cast<QAccessibleAnnouncementEvent *>(event)->message();
        });
        const auto leave = qScopeGuard([&] {
            QAccessible::installUpdateHandler(before);
            QAccessible::setActive(false);
        });
        QVERIFY(p.windows->holders()
                        ->settingsOf(idToText(m_home))
                        ->addSite(u"lava.example"_s, true));
        QTRY_VERIFY(
                said.contains(u"Only this site opens in home. Everything else stays closed."_s));
        // Another one is being typed.
        said.clear();
        typeInto(field(), u"moon.example"_s);
        QTRY_COMPARE(said, QStringList{u"Allow moon.example."_s});
        said.clear();
        QVERIFY(p.windows->sessions()->session(m_home)->lock(ProfileSession::LockReason::Idle));
        QVERIFY(p.becomesLocked(m_home));
        QTest::qWait(300);
        QCOMPARE(said, QStringList());
    }

    // Line 8, with the shortest time that a kid can choose.
    void lockedWithoutUse()
    {
        Program &p = *m_program;
        BrowserWindow *first = openProfile(m_home);
        QVERIFY(first);
        auto *settings =
                shownOwner(first->window())->property("settings").value<ProfileSettingsEditor *>();
        QVERIFY(settings && settings->available());
        settings->setLockMinutes(1);
        BrowserWindow *second = openAnother(first);
        QVERIFY(second);
        // Used in one window, and only there, for longer than that.
        QVERIFY(Program::use(second));
        for (int i = 0; i < 16; ++i) {
            QTest::qWait(5000);
            QTest::keyClick(second->window(), Qt::Key_Shift);
        }
        QVERIFY(p.isUnlocked(m_home));
        // Open in both, but only in the background: using Guest is not using it.
        QVERIFY(Program::choose(first, u"No profile"_s));
        QVERIFY(Program::choose(second, u"Guest"_s));
        QTimer elsewhere;
        connect(&elsewhere, &QTimer::timeout, this,
                [&] { QTest::keyClick(second->window(), Qt::Key_Shift); });
        elsewhere.start(3000);
        QVERIFY(waitFor([&] { return p.state(m_home) != State::Unlocked; }, 90000));
        QVERIFY(p.becomesLocked(m_home));
        elsewhere.stop();
        QCOMPARE(second->entries()->kind(), WindowEntries::Guest);
        QVERIFY(Program::choose(second, u"home"_s));
        QVERIFY(hasText(second, u"Locked after 1 minute without use"_s));
    }

    // Line 9.
    void lastTab_data()
    {
        QTest::addColumn<int>("kind");
        QTest::newRow("No profile") << int(EntryKind::NoProfile);
        QTest::newRow("Guest") << int(EntryKind::Guest);
        QTest::newRow("profile") << int(EntryKind::Profile);
    }
    void lastTab()
    {
        QFETCH(int, kind);
        Program &p = *m_program;
        BrowserWindow *window = kind == int(EntryKind::Profile) ? openProfile(m_home)
                                                                : p.windows->open(EntryKind(kind));
        QVERIFY(Program::isShown(window));
        QVERIFY(p.open(window, u"strict.html"_s, u"Strict"_s));
        const QPointer<BrowsingContext> context = Program::pageOf(window)->context();
        const TabId tab = Program::tabsOf(window)->activeTab();
        QVERIFY(Program::use(window));
        QTest::keyClick(window->window(), Qt::Key_W, Qt::ControlModifier);
        QTRY_VERIFY_WITH_TIMEOUT(Program::tabsOf(window)->activeTab() != tab, patience);
        QTRY_COMPARE(Program::tabsOf(window)->rowCount(), 1);
        QTRY_VERIFY(Program::hasNewTab(window));
        QCOMPARE(Program::pageOf(window)->context(), context.data());
        QVERIFY(window->window()->isVisible());
        QCOMPARE(int(window->entries()->kind()), kind);
        QCOMPARE(p.windows->closing()->isAsking(), false);
    }

    // Line 10.
    void anotherWindow_data() { lastTab_data(); }
    void anotherWindow()
    {
        QFETCH(int, kind);
        Program &p = *m_program;
        BrowserWindow *window = kind == int(EntryKind::Profile) ? openProfile(m_home)
                                                                : p.windows->open(EntryKind(kind));
        QVERIFY(Program::isShown(window));
        BrowserWindow *second = openAnother(window);
        QVERIFY(second);
        QCOMPARE(int(second->entries()->kind()), kind);
        QTRY_VERIFY(Program::hasNewTab(second));
        for (const BrowserWindow *one : {window, second})
            QTRY_VERIFY(Program::pageOf(one)->context());
        QCOMPARE(Program::pageOf(second)->context() == Program::pageOf(window)->context(),
                 kind == int(EntryKind::Profile));
        // Of a locked profile it is another page to unlock it.
        if (kind != int(EntryKind::Profile))
            return;
        QVERIFY(Program::press(window, u"Lock all"_s));
        QVERIFY(p.becomesLocked(m_home));
        BrowserWindow *third = openAnother(second);
        QVERIFY(third);
        QCOMPARE(third->entries()->profile(), m_home);
        QTRY_COMPARE(passwordInputs(third->window()).size(), 1);
    }

    // A link from another program goes where the kid was last, and that window comes forward.
    void openedFromOutside_data() { lastTab_data(); }
    void openedFromOutside()
    {
        QFETCH(int, kind);
        Program &p = *m_program;
        BrowserWindow *window = kind == int(EntryKind::Profile) ? openProfile(m_home)
                                                                : p.windows->open(EntryKind(kind));
        QVERIFY(Program::isShown(window));
        QVERIFY(p.open(window, u"form.html"_s, u"Form"_s));
        BrowserWindow *other = p.windows->open();
        QVERIFY(Program::isShown(other));
        QVERIFY(Program::use(window));
        const QPointer<PageView> before = Program::pageOf(window);
        window->window()->showMinimized();

        QCOMPARE(p.windows->openFromOutside(startAddress({server(u"volcano.html"_s)})),
                 Answer::Done);
        QCOMPARE(p.windows->windows().size(), 2);
        QTRY_VERIFY(window->window()->isActive());
        const WindowTabs *tabs = Program::tabsOf(window);
        QCOMPARE(tabs->rowCount(), 2);
        QCOMPARE(tabs->rowOf(tabs->activeTab()), 1);
        QCOMPARE(Program::tabsOf(other)->rowCount(), 1);
        QVERIFY(waitFor([&] { return Program::pageOf(window)->title() == u"Volcanoes"; }));
        QCOMPARE(Program::pageOf(window)->context(), before->context());
        QCOMPARE(before->title(), u"Form"_s);

        // The next one, before the first is there, and in their order.
        for (const QString &page : {u"strict.html"_s, u"long.html"_s, u"deep.html"_s})
            QCOMPARE(p.windows->openFromOutside(startAddress({server(page)})), Answer::Done);
        QCOMPARE(tabs->rowCount(), 5);
        QTRY_VERIFY_WITH_TIMEOUT(Program::pageOf(window)->address().path() == u"/deep.html"_s,
                                 patience);
        const auto pathOf = [&](int row) {
            return tabs->index(row).data(TabListModel::AddressRole).toUrl().path();
        };
        QTRY_COMPARE_WITH_TIMEOUT(pathOf(2), u"/strict.html"_s, patience);
        QTRY_COMPARE_WITH_TIMEOUT(pathOf(3), u"/long.html"_s, patience);
    }

    // As with 20 quick clicks on a slow computer.
    void openedFromOutsideInTheOrderOfTheClicks()
    {
        Program &p = *m_program;
        const auto wanted = [&](int number) {
            StartAddress start = startAddress({server(u"strict.html?%1"_s.arg(number))});
            start.started = 100 + number;
            return start;
        };
        BrowserWindow *window = p.windows->openInitial(wanted(2));
        QVERIFY(Program::isShown(window));
        for (const int number : {1, 5, 3, 4, 7, 6})
            QCOMPARE(p.windows->openFromOutside(wanted(number)), Answer::Done);
        const WindowTabs *tabs = Program::tabsOf(window);
        QCOMPARE(tabs->rowCount(), 7);
        QCOMPARE(tabs->rowOf(tabs->activeTab()), 6);
        for (int row = 0; row < 7; ++row) {
            QTRY_COMPARE_WITH_TIMEOUT(
                    tabs->index(row).data(TabListModel::AddressRole).toUrl().query(),
                    QString::number(row + 1), patience);
        }
    }

    void openedFromOutsideWithoutAnAddress()
    {
        Program &p = *m_program;
        BrowserWindow *guest = p.windows->open(EntryKind::Guest);
        QVERIFY(Program::isShown(guest));
        BrowserWindow *other = p.windows->open();
        QVERIFY(Program::isShown(other));
        QVERIFY(Program::use(guest));
        QCOMPARE(p.windows->openFromOutside({}), Answer::Done);
        QCOMPARE(p.windows->windows().size(), 3);
        const BrowserWindow *opened = p.windows->windows().last();
        QCOMPARE(opened->entries()->kind(), WindowEntries::Guest);
        QCOMPARE(Program::tabsOf(guest)->rowCount(), 1);
    }

    // Also with the first window of the program.
    void textFromOutsideThatIsNoAddress_data()
    {
        QTest::addColumn<bool>("first");
        QTest::newRow("first window") << true;
        QTest::newRow("new tab") << false;
    }

    void textFromOutsideThatIsNoAddress()
    {
        QFETCH(bool, first);
        Program &p = *m_program;
        const QString text = u"/home/kid/page.html"_s;
        const StartAddress start = startAddress({text});
        BrowserWindow *window = first ? p.windows->openInitial(start) : p.windows->open();
        QVERIFY(Program::isShown(window));
        if (!first)
            QCOMPARE(p.windows->openFromOutside(start), Answer::Done);
        QCOMPARE(Program::tabsOf(window)->rowCount(), first ? 1 : 2);
        const PageView *view = Program::pageOf(window);
        QVERIFY(waitFor([&] { return view->isOwnPage() && !view->isLoading(); }));
        // Ready to be corrected, as if it was typed there.
        QTRY_COMPARE(addressText(window), text);
        QVERIFY(!window->isWelcoming());
    }

    void questionsAndFormsStayInFront()
    {
        Program &p = *m_program;
        const QStringList link{server(u"volcano.html"_s)};
        BrowserWindow *window = p.windows->open();
        QVERIFY(Program::isShown(window));
        QVERIFY(p.open(window, u"strict.html"_s, u"Strict"_s));
        PageView *asking = Program::pageOf(window);
        run(asking, u"setTimeout(() => { document.title = prompt('Name?', 'lava') }, 0)"_s);
        QTRY_COMPARE_WITH_TIMEOUT(asking->dialogs()->kind(), Kind::Prompt, patience);
        QCOMPARE(p.windows->openFromOutside(startAddress(link)), Answer::Done);
        const WindowTabs *tabs = Program::tabsOf(window);
        QCOMPARE(tabs->rowCount(), 2);
        QCOMPARE(tabs->rowOf(tabs->activeTab()), 0);
        QCOMPARE(asking->dialogs()->kind(), Kind::Prompt);
        QVERIFY(Window(window->window()).press(u"OK"_s));
        QVERIFY(waitFor([&] { return asking->title() == u"lava"; }));

        // The form for a new profile, with something in it.
        QVERIFY(Program::press(window, u"Add profile"_s));
        QQuickItem *handle = nullptr;
        QTRY_VERIFY((handle = handleField(window->window())));
        typeInto(handle, u"Krakatoa"_s);
        QCOMPARE(p.windows->openFromOutside(startAddress(link)), Answer::Done);
        QCOMPARE(tabs->rowCount(), 3);
        QTest::qWait(300);
        QCOMPARE(handleField(window->window()), handle);
        QCOMPARE(handle->property("text"), u"Krakatoa"_s);
        QVERIFY(Program::pressControl(window, u"Cancel"_s));
        QVERIFY(waitFor([&] { return Program::pageOf(window)->title() == u"Volcanoes"; }));

        // Settings are no question: the page is what the kid wants to see now.
        QVERIFY(Program::press(window, u"Settings"_s));
        QVERIFY(hasText(window, u"Settings for Guest and No profile"_s));
        QCOMPARE(p.windows->openFromOutside(startAddress(link)), Answer::Done);
        QTRY_VERIFY(
                !Window(window->window()).itemWith("text", u"Settings for Guest and No profile"_s));
        QCOMPARE(tabs->rowCount(), 4);

        // Picking an icon is not finished, and the page is behind it.
        QVERIFY(Program::press(window, u"Settings"_s));
        QVERIFY(Program::pressControl(window, u"Pick an icon"_s));
        QVERIFY(hasText(window, u"Pick an icon for No profile"_s));
        // Not valid anywhere else. The usual picture has an empty one.
        const auto iconWithKeyboard = [&] {
            const QQuickItem *item = window->window()->activeFocusItem();
            return item ? item->property("iconId") : QVariant();
        };
        QTRY_VERIFY(iconWithKeyboard().isValid());
        const QVariant icon = iconWithKeyboard();
        QCOMPARE(p.windows->openFromOutside(startAddress(link)), Answer::Done);
        QCOMPARE(tabs->rowCount(), 5);
        QTest::qWait(300);
        QVERIFY(hasText(window, u"Pick an icon for No profile"_s));
        // The keyboard stays there, too.
        QCOMPARE(iconWithKeyboard(), icon);
        QTest::keyClick(window->window(), Qt::Key_Right);
        QTRY_VERIFY(iconWithKeyboard().isValid() && iconWithKeyboard() != icon);
    }

    // As the page for an icon does.
    void colorPageStaysInFront()
    {
        Program &p = *m_program;
        BrowserWindow *window = p.windows->open();
        QVERIFY(Program::isShown(window));
        QVERIFY(Program::press(window, u"Settings"_s));
        QVERIFY(Program::pressControl(window, u"Pick a color"_s));
        QVERIFY(hasText(window, u"Pick a color for No profile"_s));
        const StartAddress start = startAddress({server(u"volcano.html"_s)});
        QCOMPARE(p.windows->openFromOutside(start), Answer::Done);
        QCOMPARE(Program::tabsOf(window)->rowCount(), 2);
        QTest::qWait(300);
        QVERIFY(hasText(window, u"Pick a color for No profile"_s));
    }

    // It comes after the answer, wherever that leads.
    void openedFromOutsideWhileClosing_data()
    {
        QTest::addColumn<bool>("closes");
        QTest::newRow("closed") << true;
        QTest::newRow("stayed") << false;
    }

    void openedFromOutsideWhileClosing()
    {
        QFETCH(bool, closes);
        Program &p = *m_program;
        BrowserWindow *other = p.windows->open();
        QVERIFY(Program::isShown(other));
        const QPointer<BrowserWindow> window = p.windows->open();
        QVERIFY(Program::isShown(window));
        QVERIFY(p.open(window, u"asking.html?quiet"_s, u"Asking"_s));
        QVERIFY(ask(window));
        QVERIFY(Program::use(window));
        Window(window->window()).click(Program::pageOf(window));
        p.windows->closing()->closeWindow(window->entries()->window());
        QTRY_COMPARE_WITH_TIMEOUT(Program::pageOf(window)->dialogs()->kind(), Kind::Close,
                                  patience);
        QSignalSpy settled(p.windows.get(), &BrowserWindows::settled);
        const StartAddress start = startAddress({server(u"volcano.html"_s)});
        QCOMPARE(p.windows->openFromOutside(start), Answer::Later);
        QCOMPARE(Program::pageOf(window)->dialogs()->kind(), Kind::Close);
        QCOMPARE(settled.size(), 0);
        QVERIFY(Window(window->window()).press(closes ? u"Close"_s : u"Stay here"_s));
        QTRY_VERIFY(!settled.isEmpty());
        QCOMPARE(p.windows->openFromOutside(start), Answer::Done);
        const BrowserWindow *shows = closes ? other : window.data();
        if (closes)
            QTRY_VERIFY(!window);
        QCOMPARE(Program::tabsOf(shows)->rowCount(), 2);
        QVERIFY(waitFor([&] { return Program::pageOf(shows)->title() == u"Volcanoes"; }));
    }

    // Names in .home, wherever they come from, by the profile that they open in.
    void homeDomains()
    {
        Program &p = *m_program;
        const QUrl plain(u"http://nas.home"_s);
        const QUrl safe(u"https://nas.home"_s);
        const auto asksFor = [](const BrowserWindow *window, const QUrl &address) {
            return waitFor([&] {
                const PageView *view = Program::pageOf(window);
                return view && view->address() == address;
            });
        };
        const auto type = [](const BrowserWindow *window) {
            QTest::keyClick(window->window(), Qt::Key_L, Qt::ControlModifier);
            for (const char letter : "nas.home")
                if (letter)
                    QTest::keyClick(window->window(), letter);
            QTest::keyClick(window->window(), Qt::Key_Return);
        };
        BrowserWindow *window = openPlace(EntryKind::Profile);
        QVERIFY(window && Program::use(window));
        type(window);
        QVERIFY(asksFor(window, safe));
        auto *settings =
                shownOwner(window->window())->property("settings").value<ProfileSettingsEditor *>();
        QVERIFY(settings);
        settings->setHomeDomains(true);
        // From the next address on.
        QCOMPARE(Program::pageOf(window)->address(), safe);
        type(window);
        QVERIFY(asksFor(window, plain));

        BrowserWindow *guest = openPlace(EntryKind::Guest);
        QVERIFY(guest && Program::use(guest));
        type(guest);
        QVERIFY(asksFor(guest, safe));
        // From another program, to the place used last and to one that it names.
        StartAddress link = startAddress({u"nas.home"_s});
        QCOMPARE(p.windows->openFromOutside(link), Answer::Done);
        QCOMPARE(Program::tabsOf(guest)->rowCount(), 2);
        QVERIFY(asksFor(guest, safe));
        link.place = idOf({EntryKind::Profile, m_home});
        QCOMPARE(p.windows->openFromOutside(link), Answer::Done);
        QCOMPARE(guest->entries()->profile(), m_home);
        QVERIFY(asksFor(guest, plain));

        // It waits for the password, and the profile still knows.
        p.windows->sessions()->lockAll(ProfileSession::LockReason::Kid);
        QVERIFY(p.allLock());
        QCOMPARE(p.windows->openFromOutside(link), Answer::Done);
        QVERIFY(Program::unlock(guest));
        QVERIFY(asksFor(guest, plain));
    }

    // The page that a new tab of a profile begins with.
    void startPage()
    {
        Program &p = *m_program;
        BrowserWindow *window = p.windows->open(EntryKind::Profile, m_home);
        QVERIFY(Program::isShown(window) && Program::unlock(window));
        const auto isThere = [](const BrowserWindow *shown) {
            return waitFor([&] {
                const PageView *view = Program::pageOf(shown);
                return view && view->isStartPage() && !view->isLoading();
            });
        };
        // What the page says about itself.
        const auto says = [](const BrowserWindow *shown, const QString &script,
                             const QString &expected) {
            PageView *view = Program::pageOf(shown);
            run(view, u"Promise.resolve(%1).then(said => document.title = said)"_s.arg(script));
            const bool isRight = waitFor([&] { return view->title() == expected; });
            if (!isRight)
                qWarning() << "The page says" << view->title();
            return isRight;
        };
        const QString heading = u"document.querySelector('h1').textContent"_s;
        QVERIFY(isThere(window));
        PageView *view = Program::pageOf(window);
        QCOMPARE(view->title(), u"New tab"_s);
        QCOMPARE(view->shownAddress(), QString());
        QCOMPARE(addressText(window), QString());
        QVERIFY(window->window()->activeFocusItem()->inherits("QQuickTextField"));
        QVERIFY(!view->isOwnPage() && !view->isEmpty() && !view->canGoBack());
        QVERIFY(says(window, heading, u"home is unlocked"_s));
        QVERIFY(says(window,
                     u"document.fonts.ready.then(fonts => [...fonts].map(font => font.status) + ' '"
                     " + document.images[0].naturalWidth)"_s,
                     u"loaded,loaded 140"_s));

        // No script runs in it, and nothing comes from elsewhere.
        p.server.clear();
        run(view,
            u"document.title = 'quiet';"
            "document.body.insertAdjacentHTML('beforeend',"
            " `<img src=x onerror=\"document.title = 'loud'\"><img src=\"%1\">`);"
            "const script = document.createElement('script');"
            "script.textContent = \"document.title = 'loud'\"; document.body.append(script);"
            "fetch('%1').catch(() => {})"_s.arg(server(u"picture.png"_s)));
        QTest::qWait(700);
        QCOMPARE(view->title(), u"quiet"_s);
        QCOMPARE(p.server.requests(), QStringList());

        // Links lead from it as from any page, and Back leads to it.
        run(view,
            u"const link = document.createElement('a'); link.href = '%1';"
            "document.body.append(link); link.click()"_s.arg(server(u"volcano.html"_s)));
        QVERIFY(waitFor([&] { return view->title() == u"Volcanoes" && !view->isLoading(); }));
        QVERIFY(!view->isStartPage());
        QCOMPARE(p.server.referrers().value(0), QString());

        // No site can show it, lead to it or read it.
        const int tabs = Program::tabsOf(window)->rowCount();
        QVERIFY(says(
                window,
                u"(async () => {"
                " const image = await new Promise(done => { const image = new Image;"
                "  image.onload = () => done('shown'); image.onerror = () => done('hidden');"
                "  image.src = 'page://start/picture.png'; });"
                " const text = await fetch('page://start/').then(() => 'read', () => 'closed');"
                " const frame = document.createElement('iframe'); frame.src = 'page://start/';"
                " document.body.append(frame);"
                " const link = document.createElement('a'); link.href = 'page://start/';"
                " document.body.append(link); link.click(); window.open('page://start/');"
                " await new Promise(done => setTimeout(done, 500)); location = 'page://start/';"
                " await new Promise(done => setTimeout(done, 500));"
                " return image + ' ' + text })()"_s,
                u"hidden closed"_s));
        QVERIFY(!view->isStartPage());
        QCOMPARE(Program::tabsOf(window)->rowCount(), tabs);

        QVERIFY(Program::use(window));
        QTest::keyClick(window->window(), Qt::Key_Left, Qt::AltModifier);
        QVERIFY(isThere(window));
        QCOMPARE(addressText(window), QString());

        // Guest and No profile have none.
        BrowserWindow *guest = openPlace(EntryKind::Guest);
        QVERIFY(guest && Program::use(guest));
        QTest::keyClick(guest->window(), Qt::Key_T, Qt::ControlModifier);
        QTest::qWait(300);
        QVERIFY(Program::pageOf(guest)->isEmpty() && !Program::pageOf(guest)->isStartPage());
    }

    void startPageWithoutARecord()
    {
        Program &p = *m_program;
        BrowserWindow *window = p.windows->open(EntryKind::Profile, m_home);
        QVERIFY(Program::isShown(window) && Program::unlock(window));
        QVERIFY(waitFor([&] { return Program::pageOf(window)->title() == u"New tab"; }));
        SiteRecordsModel *records =
                p.windows->holders()->recordsOf(window->entries()->selectedEntry());
        QVERIFY(records);
        QVERIFY(p.open(window, u"volcano.html"_s, u"Volcanoes"_s));
        records->setActive(true);
        // Only the site has one.
        QTRY_COMPARE_WITH_TIMEOUT(records->rowCount(), 1, patience);
        QCOMPARE(records->index(0, 0).data(SiteRecordsModel::Site).toString(), u"127.0.0.1"_s);
    }

    // It follows the handle as long as nobody has saved another one. That one stays in the profile.
    void savedStartPage()
    {
        Program &p = *m_program;
        BrowserWindow *window = p.windows->open(EntryKind::Profile, m_home);
        QVERIFY(Program::isShown(window) && Program::unlock(window));
        const auto begins = [&](const QString &heading) {
            QTest::keyClick(window->window(), Qt::Key_T, Qt::ControlModifier);
            return waitFor([&] {
                PageView *view = Program::pageOf(window);
                if (!view || !view->isStartPage() || view->isLoading())
                    return false;
                run(view, u"document.title = document.querySelector('h1').textContent"_s);
                return view->title() == heading;
            });
        };
        QVERIFY(Program::use(window));
        QVERIFY(begins(u"home is unlocked"_s));
        QCOMPARE(p.windows->sessions()->registry().setHandle(m_home, u"den"_s),
                 RegistryResult::Done);
        QVERIFY(begins(u"den is unlocked"_s));

        ProfileSettings settings = *m_engine.profiles()->settings(m_home);
        settings.startPage = u"<!doctype html><h1>M\u00fc\U0001f30b</h1>"_s;
        QVERIFY(m_engine.profiles()->setSettings(m_home, settings));
        QVERIFY(begins(u"M\u00fc\U0001f30b"_s));
        QCOMPARE(p.windows->sessions()->registry().setHandle(m_home, u"nest"_s),
                 RegistryResult::Done);
        QVERIFY(begins(u"M\u00fc\U0001f30b"_s));
        QVERIFY(!isWrittenDown(u"M\u00fc\U0001f30b"_s.toUtf8()));

        p.windows->sessions()->lockAll(ProfileSession::LockReason::Kid);
        QVERIFY(p.allLock());
        QVERIFY(!isWrittenDown(u"M\u00fc\U0001f30b"_s.toUtf8()));
        QVERIFY(Program::unlock(window));
        QVERIFY(begins(u"M\u00fc\U0001f30b"_s));
        // Another profile has its own.
        QVERIFY(Program::choose(window, u"school"_s));
        QVERIFY(Program::unlock(window));
        QVERIFY(begins(u"school is unlocked"_s));
    }

    // A profile remembers it, in all its windows. In Guest it is the window's.
    void connectorLines()
    {
        Program &p = *m_program;
        const QString hide = u"Hide connector lines"_s;
        const QString show = u"Show connector lines"_s;
        const auto has = [](const BrowserWindow *window, const QString &name) {
            return waitFor([&] { return Program::control(window, name) != nullptr; });
        };
        // The line for what the mouse is on. It is there in any case, for the way to the source.
        const auto lineInk = [](const BrowserWindow *window) -> std::optional<double> {
            const Window shown(window->window());
            QQuickItem *line = nullptr;
            shown.moveOnPage(5, 5);
            const bool isThere = waitFor([&] {
                shown.moveOnPage(40, 40);
                return (line = shown.itemWith("objectName", u"joiningLine"_s)) != nullptr;
            });
            return isThere ? std::optional(line->opacity()) : std::nullopt;
        };
        BrowserWindow *first = openProfile(m_home);
        QVERIFY(first && p.open(first, u"volcano.html"_s, u"Volcanoes"_s));
        BrowserWindow *second = openAnother(first);
        QVERIFY(second && has(first, hide) && has(second, hide));
        QVERIFY(Program::use(first));
        QCOMPARE(lineInk(first), std::optional(1.0));
        QVERIFY(Program::pressControl(first, hide));
        QVERIFY(has(first, show) && has(second, show));
        QCOMPARE(lineInk(first), std::optional(0.0));

        BrowserWindow *guest = openPlace(EntryKind::Guest);
        QVERIFY(guest && Program::pressControl(guest, hide) && has(guest, show));
        // Another profile in the same window, and back.
        QVERIFY(Program::choose(guest, u"school"_s));
        QVERIFY(Program::unlock(guest) && has(guest, hide));
        QVERIFY(Program::choose(guest, u"Guest"_s));
        QVERIFY(has(guest, show));
        BrowserWindow *otherGuest = p.windows->open(EntryKind::Guest);
        QVERIFY(Program::isShown(otherGuest) && has(otherGuest, hide));

        p.windows->sessions()->lockAll(ProfileSession::LockReason::Kid);
        QVERIFY(p.allLock());
        p.start();
        first = openProfile(m_home);
        QVERIFY(first && has(first, show));
        QVERIFY(Program::pressControl(first, show));
        QVERIFY(has(first, hide));
        guest = openPlace(EntryKind::Guest);
        QVERIFY(guest && has(guest, hide));
    }

    // Links from other programs wait behind the lock page of the window used last, all of them,
    // and one in the page's menu does the same.
    void openedFromOutsideOverALockPage()
    {
        Program &p = *m_program;
        BrowserWindow *window = p.windows->open(EntryKind::Profile, m_home);
        QVERIFY(Program::isShown(window));
        BrowserWindow *other = p.windows->open();
        QVERIFY(Program::isShown(other));
        QVERIFY(Program::use(window));
        window->window()->showMinimized();
        p.server.clear();
        const QString text = u"/home/kid/page.html"_s;
        // In the order of the clicks, and not in the one in which they came.
        const QStringList links{server(u"volcano.html"_s), text, server(u"strict.html"_s)};
        for (const int number : {1, 2, 0}) {
            StartAddress start = startAddress({links.at(number)});
            start.started = 100 + number;
            QCOMPARE(p.windows->openFromOutside(start), Answer::Done);
        }
        QTRY_VERIFY(window->window()->isActive());
        QCOMPARE(p.windows->windows().size(), 2);
        QCOMPARE(Program::tabsOf(other)->rowCount(), 1);
        QCOMPARE(window->entries()->profile(), m_home);
        QTRY_COMPARE(passwordInputs(window->window()).size(), 1);
        QTRY_VERIFY(passwordInputs(window->window()).first()->hasActiveFocus());
        QTest::qWait(300);
        QCOMPARE(p.server.requests(), QStringList());
        QVERIFY(p.windows->sessions()->allLocked());

        // One takes the unused tab, the others get their own, and the last is in front.
        QVERIFY(Program::unlock(window));
        const WindowTabs *tabs = Program::tabsOf(window);
        QCOMPARE(tabs->rowCount(), 3);
        QCOMPARE(tabs->rowOf(tabs->activeTab()), 2);
        // The first pages after unlocking wait for the disk.
        QVERIFY(waitFor([&] { return Program::pageOf(window)->title() == u"Strict"; },
                        Program::profilePatience));
        const auto titleOf = [&](int row) {
            return tabs->index(row).data(TabListModel::TitleRole).toString();
        };
        QTRY_COMPARE_WITH_TIMEOUT(titleOf(0), u"Volcanoes"_s, patience);
        QTest::keyClick(window->window(), Qt::Key_Tab, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(Program::pageOf(window)->isOwnPage());
        QTRY_COMPARE(addressText(window), text);
        // From now on they open at once.
        QCOMPARE(p.windows->openFromOutside(startAddress({server(u"long.html"_s)})), Answer::Done);
        QCOMPARE(tabs->rowCount(), 4);
        QVERIFY(!window->entries()->isLinkWaiting());
    }

    // Leaving the lock page forgets them. What comes while a form for another profile lies over
    // it would be forgotten there, too: it is shown without a profile instead.
    void openedFromOutsideOverAForm()
    {
        Program &p = *m_program;
        BrowserWindow *window = p.windows->open(EntryKind::Profile, m_home);
        QVERIFY(Program::isShown(window) && Program::use(window));
        QCOMPARE(p.windows->openFromOutside(startAddress({server(u"strict.html"_s)})),
                 Answer::Done);
        QVERIFY(window->entries()->isLinkWaiting());
        QVERIFY(Program::press(window, u"Add profile"_s));
        QTRY_VERIFY(!window->entries()->isLinkWaiting());
        QQuickItem *handle = nullptr;
        QTRY_VERIFY((handle = handleField(window->window())));
        typeInto(handle, u"Krakatoa"_s);
        QCOMPARE(p.windows->openFromOutside(startAddress({server(u"volcano.html"_s)})),
                 Answer::Done);
        QCOMPARE(p.windows->windows().size(), 2);
        const BrowserWindow *opened = p.windows->windows().last();
        QCOMPARE(opened->entries()->kind(), WindowEntries::NoProfile);
        QVERIFY(waitFor([&] { return Program::pageOf(opened)->title() == u"Volcanoes"; }));
        QCOMPARE(handleField(window->window()), handle);
        QCOMPARE(handle->property("text"), u"Krakatoa"_s);
        QVERIFY(p.windows->sessions()->allLocked());

        QVERIFY(Program::pressControl(window, u"Cancel"_s));
        QTRY_COMPARE(passwordInputs(window->window()).size(), 1);
        QVERIFY(Program::unlock(window));
        QVERIFY(Program::hasNewTab(window));
        QCOMPARE(Program::tabsOf(window)->rowCount(), 1);
    }

    // Another program can name the place. That is selected then, and what is there stays.
    void openedInAPlace_data()
    {
        QTest::addColumn<int>("kind");
        QTest::addColumn<bool>("running");
        for (const bool running : {true, false}) {
            const char *when = running ? "running" : "first window";
            QTest::addRow("No profile, %s", when) << int(EntryKind::NoProfile) << running;
            QTest::addRow("Guest, %s", when) << int(EntryKind::Guest) << running;
            QTest::addRow("locked profile, %s", when) << int(EntryKind::Profile) << running;
        }
    }

    void openedInAPlace()
    {
        QFETCH(int, kind);
        QFETCH(bool, running);
        Program &p = *m_program;
        const Place place{EntryKind(kind), kind == int(EntryKind::Profile) ? m_school : QUuid()};
        BrowserWindow *window = nullptr;
        QPointer<PageView> before;
        if (running) {
            window = place.kind == EntryKind::Guest ? p.windows->open()
                                                    : p.windows->open(EntryKind::Guest);
            QVERIFY(Program::isShown(window) && Program::use(window));
            QVERIFY(p.open(window, u"form.html"_s, u"Form"_s));
            before = Program::pageOf(window);
            QCOMPARE(p.windows->openFromOutside(linkIn(idOf(place), u"volcano.html"_s)),
                     Answer::Done);
        } else {
            window = p.windows->openInitial(linkIn(idOf(place), u"volcano.html"_s));
            QVERIFY(Program::isShown(window));
        }
        QCOMPARE(p.windows->windows().size(), 1);
        QCOMPARE(int(window->entries()->kind()), kind);
        QCOMPARE(window->entries()->profile(), place.profile);
        if (place.kind == EntryKind::Profile) {
            QVERIFY(window->entries()->isLinkWaiting());
            QVERIFY(Program::unlock(window));
        }
        QVERIFY(waitFor(
                [&] {
                    return Program::pageOf(window)
                            && Program::pageOf(window)->title() == u"Volcanoes";
                },
                Program::profilePatience));
        // It takes the first tab where that is unused.
        QCOMPARE(Program::tabsOf(window)->rowCount(), 1);
        if (running) {
            QVERIFY(before);
            QCOMPARE(before->title(), u"Form"_s);
        }
    }

    // For the question before a profile is deleted, which can be asked in any of them.
    void laterWindowKnowsWhatIsBeingSaved()
    {
        Program &p = *m_program;
        BrowserWindow *first = openPlace(EntryKind::Profile);
        QVERIFY(first);
        const auto *owner = first->window()->property("currentOwner").value<QObject *>();
        QVERIFY(owner);
        auto *downloads = owner->property("downloads").value<DownloadList *>();
        QVERIFY(downloads);
        const auto id = downloads->add({.fileName = u"a.pdf"_s,
                                        .size = 10,
                                        .save = [](const QString &folder, const QString &name)
                                                -> std::variant<QString, SaveProblem> {
                                            return QString(folder + u'/' + name);
                                        },
                                        .cancel = [] {},
                                        .source = {}});
        downloads->save(id, u"homework.pdf"_s, 0);
        const auto savedIn = [](const BrowserWindow *window) {
            return window->window()->property("savingNames").toString();
        };
        QCOMPARE(savedIn(first), u"homework.pdf"_s);
        const BrowserWindow *second = p.windows->openAs(*first);
        QVERIFY(Program::isShown(second));
        QCOMPARE(savedIn(second), u"homework.pdf"_s);
        downloads->cancel(id);
        QCOMPARE(savedIn(second), QString());
    }

    // Two locked profiles, too: what waits for one isn't lost because of the other.
    void quickLinksForDifferentPlaces()
    {
        Program &p = *m_program;
        BrowserWindow *window = p.windows->open();
        QVERIFY(Program::isShown(window) && Program::use(window));
        const QStringList places{idOf({EntryKind::NoProfile}), idOf({EntryKind::Guest}),
                                 idOf({EntryKind::Profile, m_home}),
                                 idOf({EntryKind::Profile, m_school})};
        for (int i = 0; i < 12; ++i) {
            const QString page = u"strict.html?%1"_s.arg(i);
            QCOMPARE(p.windows->openFromOutside(linkIn(places.at(i % 4), page, 100 + i)),
                     Answer::Done);
        }
        QCOMPARE(p.windows->windows().size(), 1);
        QCOMPARE(window->entries()->profile(), m_school);
        const auto shown = [&] {
            QStringList numbers;
            const WindowTabs *tabs = Program::tabsOf(window);
            for (int row = 0; tabs && row < tabs->rowCount(); ++row)
                numbers << tabs->index(row).data(TabListModel::AddressRole).toUrl().query();
            return numbers.join(u' ');
        };
        QVERIFY(Program::unlock(window));
        QTRY_COMPARE_WITH_TIMEOUT(shown(), u"3 7 11"_s, Program::profilePatience);
        // Brought here by a link, and not by leaving the other one.
        QCOMPARE(p.windows->openFromOutside(linkIn(places.at(2), u"strict.html?14"_s, 114)),
                 Answer::Done);
        QVERIFY(Program::unlock(window));
        QTRY_COMPARE_WITH_TIMEOUT(shown(), u"2 6 10 14"_s, Program::profilePatience);
        QVERIFY(Program::choose(window, u"Guest"_s));
        QTRY_COMPARE_WITH_TIMEOUT(shown(), u"1 5 9"_s, patience);
        QVERIFY(Program::choose(window, u"No profile"_s));
        QTRY_COMPARE_WITH_TIMEOUT(shown(), u"0 4 8"_s, patience);
    }

    void unknownPlaceOpensNothing()
    {
        Program &p = *m_program;
        BrowserWindow *window = p.windows->open(EntryKind::Guest);
        QVERIFY(Program::isShown(window) && Program::use(window));
        p.server.clear();
        for (const QString &id : {idOf({EntryKind::Profile, QUuid::createUuid()}), u"home"_s})
            QCOMPARE(p.windows->openFromOutside(linkIn(id, u"volcano.html"_s)),
                     Answer::UnknownPlace);
        QVERIFY(!p.windows->openInitial(linkIn(u"home"_s, u"volcano.html"_s)));
        QTest::qWait(300);
        QCOMPARE(p.windows->windows().size(), 1);
        QCOMPARE(window->entries()->kind(), WindowEntries::Guest);
        QCOMPARE(Program::tabsOf(window)->rowCount(), 1);
        QCOMPARE(p.server.requests(), QStringList());
    }

    void placeInAWindowOfItsOwn()
    {
        Program &p = *m_program;
        BrowserWindow *window = p.windows->open(EntryKind::Guest);
        QVERIFY(Program::isShown(window) && Program::use(window));
        // The same place as in the window that is used.
        StartAddress start = linkIn({}, u"volcano.html"_s);
        start.newWindow = true;
        QCOMPARE(p.windows->openFromOutside(start), Answer::Done);
        QCOMPARE(p.windows->windows().size(), 2);
        QCOMPARE(p.windows->windows().last()->entries()->kind(), WindowEntries::Guest);
        start.place = idOf({EntryKind::NoProfile});
        QCOMPARE(p.windows->openFromOutside(start), Answer::Done);
        QCOMPARE(p.windows->windows().size(), 3);
        const BrowserWindow *last = p.windows->windows().last();
        QCOMPARE(last->entries()->kind(), WindowEntries::NoProfile);
        QVERIFY(waitFor([&] {
            return Program::pageOf(last) && Program::pageOf(last)->title() == u"Volcanoes";
        }));
        // A form that is being filled in stays, and the link gets a window, too.
        QVERIFY(Program::press(window, u"Add profile"_s));
        QQuickItem *handle = nullptr;
        QTRY_VERIFY((handle = handleField(window->window())));
        typeInto(handle, u"Krakatoa"_s);
        QCOMPARE(
                p.windows->openFromOutside(linkIn(idOf({EntryKind::NoProfile}), u"volcano.html"_s)),
                Answer::Done);
        QCOMPARE(p.windows->windows().size(), 4);
        QCOMPARE(window->entries()->kind(), WindowEntries::Guest);
        QCOMPARE(handle->property("text"), u"Krakatoa"_s);
    }

    void placeWithoutAnAddress()
    {
        Program &p = *m_program;
        BrowserWindow *window = p.windows->open();
        QVERIFY(Program::isShown(window) && Program::use(window));
        QVERIFY(Program::press(window, u"Settings"_s));
        QVERIFY(hasText(window, u"Settings for Guest and No profile"_s));
        QCOMPARE(p.windows->openFromOutside(StartAddress{.place = idOf({EntryKind::Guest})}),
                 Answer::Done);
        QCOMPARE(p.windows->windows().size(), 1);
        QCOMPARE(window->entries()->kind(), WindowEntries::Guest);
        QTRY_VERIFY(
                !Window(window->window()).itemWith("text", u"Settings for Guest and No profile"_s));
        QCOMPARE(Program::tabsOf(window)->rowCount(), 1);
    }

    // Guest and No profile: one tile, which shows the other one while the key is held.
    void oneTileForTwoPlaces()
    {
        Program &p = *m_program;
        BrowserWindow *window = openPlace(EntryKind::NoProfile);
        QVERIFY(window && Program::use(window));
        const auto tile = [&] { return bar(window).last(); };
        QCOMPARE(tile(), u"No profile"_s);
        for (const Qt::Key key : {Qt::Key_Alt, Qt::Key_Meta}) {
            QTest::keyPress(window->window(), key);
            QCOMPARE(tile(), u"Guest"_s);
            QTest::keyRelease(window->window(), key);
            QCOMPARE(tile(), u"No profile"_s);
        }
        // Showing it chooses nothing.
        QCOMPARE(window->entries()->kind(), WindowEntries::NoProfile);

        // With the keyboard.
        QQuickItem *button = Window(window->window()).button(u"No profile"_s);
        QVERIFY(button);
        button->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyPress(window->window(), Qt::Key_Alt);
        QTest::keyClick(window->window(), Qt::Key_Return, Qt::AltModifier);
        QCOMPARE(window->entries()->kind(), WindowEntries::Guest);
        QTest::keyRelease(window->window(), Qt::Key_Alt);
        // Where the window is, and the way back behind the key.
        QCOMPARE(tile(), u"Guest"_s);
        QVERIFY(button->property("selected").toBool());
        // The keyboard has gone to the address, as in every new place.
        button->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyPress(window->window(), Qt::Key_Alt);
        QCOMPARE(tile(), u"No profile"_s);
        QVERIFY(!button->property("selected").toBool());
        QTest::keyClick(window->window(), Qt::Key_Space, Qt::AltModifier);
        QTest::keyRelease(window->window(), Qt::Key_Alt);
        QCOMPARE(window->entries()->kind(), WindowEntries::NoProfile);

        // It is let go where this window doesn't hear of it.
        QTest::keyPress(window->window(), Qt::Key_Alt);
        QCOMPARE(tile(), u"Guest"_s);
        BrowserWindow *other = p.windows->open();
        QVERIFY(Program::isShown(other) && Program::use(other));
        QTRY_COMPARE(tile(), u"No profile"_s);
        QVERIFY(Program::use(window));
        QCOMPARE(tile(), u"No profile"_s);
    }

    void colorOfAPlace_data()
    {
        QTest::addColumn<EntryKind>("kind");
        QTest::newRow("No profile") << EntryKind::NoProfile;
        QTest::newRow("Guest") << EntryKind::Guest;
        QTest::newRow("profile") << EntryKind::Profile;
    }

    // At once in all windows that show the place, and it stays.
    void colorOfAPlace()
    {
        QFETCH(EntryKind, kind);
        Program &p = *m_program;
        BrowserWindow *window = openPlace(kind);
        QVERIFY(window);
        BrowserWindow *second = openAnother(window);
        QVERIFY(second);
        const auto deep = [](const BrowserWindow *from) {
            return Window(from->window())
                    .itemWith("covered", false)
                    ->property("deep")
                    .value<QColor>();
        };
        const QColor before = deep(window);
        QCOMPARE(deep(second), before);
        const auto pick = [&](const QString &name) {
            return Program::press(window, u"Settings"_s)
                    && Program::pressControl(window, u"Pick a color"_s)
                    && Program::pressControl(window, name);
        };
        QVERIFY(pick(u"Mint"_s));
        const QColor mint(0x11, 0x63, 0x4f);
        QTRY_COMPARE(deep(window), mint);
        QCOMPARE(deep(second), mint);
        if (kind == EntryKind::Profile) {
            p.windows->sessions()->lockAll(ProfileSession::LockReason::Kid);
            QVERIFY(p.allLock());
            QCOMPARE(deep(window), mint);
            QCOMPARE(deep(second), mint);
            QCOMPARE(ProfileRegistry(p.folder.path()).profile(m_home)->colorId, u"mint"_s);
            QVERIFY(Program::unlock(window));
        } else {
            const ComputerSettings stored(p.folder.path());
            QCOMPARE(kind == EntryKind::Guest ? stored.guestColor() : stored.noProfileColor(),
                     u"mint"_s);
        }
        QVERIFY(pick(u"Like the picture"_s));
        QTRY_COMPARE(deep(window), before);
        QCOMPARE(deep(second), before);
    }

    // The settings of the computer: stored, used by all windows, and how a place begins.
    void settingsOfTheComputer()
    {
        Program &p = *m_program;
        BrowserWindow *window = p.windows->open(EntryKind::Guest);
        BrowserWindow *other = p.windows->open();
        QVERIFY(Program::isShown(window) && Program::isShown(other));
        QVERIFY(p.open(other, u"strict.html"_s, u"Strict"_s));
        QTRY_VERIFY(isSourceShown(other));
        QVERIFY(p.open(window, u"strict.html"_s, u"Strict"_s));
        QTRY_VERIFY(isSourceShown(window));
        QVERIFY(Program::press(window, u"Settings"_s));
        QVERIFY(hasText(window, u"Settings for Guest and No profile"_s));
        const Window shown(window->window());
        const auto colorOf = [](const BrowserWindow *from) {
            return Window(from->window()).itemWith("covered", false)->property("deep");
        };
        const QVariant usual = colorOf(window);
        QVERIFY(Program::pressControl(window, u"Show the source beside the page"_s));
        QTRY_VERIFY(!p.windows->computer()->showSource());
        QTRY_VERIFY(!isSourceShown(other));
        QVERIFY(Program::pressControl(window, u"Pick an icon"_s));
        QVERIFY(hasText(window, u"Pick an icon for Guest"_s));
        window->window()->grabWindow();
        // Nothing has been picked yet, so the keyboard is on the usual picture.
        QTRY_VERIFY(window->window()->activeFocusItem()
                    && window->window()->activeFocusItem()->property("iconId") == u""_s);
        window->window()->grabWindow();
        QQuickItem *rocket = nullptr;
        QTRY_VERIFY((rocket = shown.itemWith("iconId", u"rocket"_s)));
        // It may be further down. As with a real click, what drawing has put off comes first.
        QCoreApplication::processEvents();
        QVERIFY(QMetaObject::invokeMethod(rocket, "clicked"));
        QTRY_COMPARE(p.windows->computer()->guestIcon(), u"rocket"_s);
        QVERIFY(hasText(window, u"Settings for Guest and No profile"_s));
        const QVariant deep = colorOf(window);
        QVERIFY(deep != usual);
        QVERIFY(deep != colorOf(other));
        // The setting also applied to the window where it was changed.
        QVERIFY(Program::pressControl(window, u"Back to Strict"_s));
        QTRY_VERIFY(!isSourceShown(window));
        const QFile file(p.folder.filePath(u"settings.json"_s));
        QCOMPARE(QJsonDocument::fromJson(readFile(file.fileName())).object(),
                 QJsonObject({{u"guestIcon"_s, u"rocket"_s}, {u"showSource"_s, false}}));

        BrowserWindow *next = p.windows->open(EntryKind::Guest);
        QVERIFY(Program::isShown(next));
        QVERIFY(p.open(next, u"strict.html"_s, u"Strict"_s));
        QCOMPARE(colorOf(next), deep);
        QVERIFY(!isSourceShown(next));
        // A profile has a value of its own.
        QVERIFY(Program::choose(next, u"home"_s));
        QVERIFY(Program::unlock(next));
        QVERIFY(p.open(next, u"strict.html"_s, u"Strict"_s));
        QTRY_VERIFY(isSourceShown(next));
        QVERIFY(Program::choose(next, u"Guest"_s));
        QTRY_VERIFY(!isSourceShown(next));

        // Back to the usual picture, in every window.
        QVERIFY(Program::press(window, u"Settings"_s));
        QVERIFY(Program::pressControl(window, u"Pick an icon"_s));
        QVERIFY(Program::pressControl(window, u"The usual picture"_s));
        QTRY_COMPARE(p.windows->computer()->guestIcon(), u"guest"_s);
        QTRY_COMPARE(colorOf(window), usual);
        QCOMPARE(colorOf(next), usual);
        QCOMPARE(ComputerSettings(p.folder.path()).guestIcon(), u"guest"_s);
    }

    // The one it gets by itself, whatever No profile and Guest show at that moment.
    void iconOfANewProfile()
    {
        Program &p = *m_program;
        BrowserWindow *window = openPlace(EntryKind::NoProfile);
        QVERIFY(window);
        ComputerSettings &computer = *p.windows->computer();
        for (int i = 0; i < 4; ++i) {
            const QString next = window->controller()->newIconId();
            QVERIFY(!next.isEmpty());
            QVERIFY(next != computer.noProfileIcon() && next != computer.guestIcon());
            if (i % 2)
                computer.pickGuestIcon(next);
            else
                computer.pickNoProfileIcon(next);
            QVERIFY(window->controller()->newIconId() != next);
        }
    }

    void sourceSettingOfAProfile()
    {
        Program &p = *m_program;
        BrowserWindow *window = openProfile(m_home);
        QVERIFY(window);
        BrowserWindow *second = openAnother(window);
        QVERIFY(second);
        QVERIFY(p.open(second, u"strict.html"_s, u"Strict"_s));
        QTRY_VERIFY(isSourceShown(second));
        QTRY_VERIFY(isSourceShown(window));
        QVERIFY(Program::openSettingsOf(window, u"Source, locking and pop-ups"_s));
        QVERIFY(Program::pressControl(window, u"Show the source beside the page"_s));
        const auto stored = [&] { return m_engine.profiles()->settings(m_home); };
        QTRY_VERIFY(stored() && !stored()->showSource);
        QTRY_VERIFY(!isSourceShown(second));
        QVERIFY(p.windows->computer()->showSource());
        QVERIFY(Program::choose(window, u"home"_s));
        QTRY_VERIFY(!isSourceShown(window));
        QVERIFY(Program::press(second, u"Close home"_s));
        // Opened again it begins with the setting.
        QVERIFY(Program::press(window, u"Close home"_s));
        QVERIFY(p.becomesLocked(m_home));
        QVERIFY(Program::choose(window, u"home"_s));
        QVERIFY(Program::unlock(window));
        QVERIFY(p.open(window, u"strict.html"_s, u"Strict"_s));
        QTest::qWait(300);
        QVERIFY(!isSourceShown(window));
    }

    // From the switch to the next address.
    void homeDomainsInTheSettings()
    {
        BrowserWindow *window = openProfile(m_home);
        QVERIFY(window);
        QVERIFY(Program::openSettingsOf(window, u"Source, locking and pop-ups"_s));
        QQuickItem *control = nullptr;
        QVERIFY(waitFor([&] {
            return (control = Program::control(window, u"Support .home local domains"_s));
        }));
        // It can be further down than the window shows.
        control->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(window->window(), Qt::Key_Space);
        const auto stored = [&] { return m_engine.profiles()->settings(m_home); };
        QTRY_VERIFY(stored() && stored()->homeDomains);
        QVERIFY(Program::choose(window, u"home"_s));
        QTest::keyClick(window->window(), Qt::Key_L, Qt::ControlModifier);
        typeInto(window->window()->activeFocusItem(), u"nas.home"_s);
        QTest::keyClick(window->window(), Qt::Key_Return);
        QVERIFY(waitFor(
                [&] { return Program::pageOf(window)->address() == QUrl(u"http://nas.home"_s); }));
    }

    void linkInANewTab_data()
    {
        QTest::addColumn<EntryKind>("kind");
        QTest::addColumn<QString>("cookies");
        QTest::newRow("No profile") << EntryKind::NoProfile << QString();
        QTest::newRow("Guest") << EntryKind::Guest << u"fromserver=1; stone=lava"_s;
        QTest::newRow("profile") << EntryKind::Profile << u"fromserver=1; stone=lava"_s;
    }
    void linkInANewTab()
    {
        QFETCH(EntryKind, kind);
        QFETCH(QString, cookies);
        BrowserWindow *window = openPlace(kind);
        QVERIFY(window && showLinks(window));
        const QPointer<PageView> page = Program::pageOf(window);
        QVERIFY(openLinkMenu(window));
        QVERIFY(Window(window->window()).choose(u"Open in new tab"_s));
        QTRY_VERIFY(Program::pageOf(window) != page);
        QCOMPARE(Program::tabsOf(window)->rowCount(), 2);
        QVERIFY(hasArrived(Program::pageOf(window), cookies));
        QTRY_VERIFY(Program::pageOf(window)->hasActiveFocus());
        QVERIFY(areLinksThere(page));
        QCOMPARE(m_program->windows->windows().size(), 1);
    }

    void linkInANewWindow_data()
    {
        QTest::addColumn<EntryKind>("kind");
        QTest::addColumn<QString>("cookies");
        QTest::newRow("No profile") << EntryKind::NoProfile << QString();
        // Every window has a Guest of its own.
        QTest::newRow("Guest") << EntryKind::Guest << QString();
        QTest::newRow("profile") << EntryKind::Profile << u"fromserver=1; stone=lava"_s;
    }
    void linkInANewWindow()
    {
        QFETCH(EntryKind, kind);
        QFETCH(QString, cookies);
        Program &p = *m_program;
        BrowserWindow *window = openPlace(kind);
        QVERIFY(window && showLinks(window));
        const QPointer<PageView> page = Program::pageOf(window);
        QVERIFY(openLinkMenu(window));
        QVERIFY(chooseWithAlt(window, u"Open in new tab"_s, u"Open in new window"_s));
        QTRY_COMPARE(p.windows->windows().size(), 2);
        BrowserWindow *opened = p.windows->windows().last();
        QVERIFY(Program::isShown(opened));
        QCOMPARE(opened->entries()->kind(), window->entries()->kind());
        QCOMPARE(opened->entries()->profile(), window->entries()->profile());
        QVERIFY(passwordInputs(opened->window()).isEmpty());
        QVERIFY(hasArrived(Program::pageOf(opened), cookies));
        QCOMPARE(Program::tabsOf(opened)->rowCount(), 1);
        QCOMPARE(Program::tabsOf(window)->rowCount(), 1);
        QCOMPARE(Program::pageOf(window), page.data());
        QVERIFY(areLinksThere(page));
        QVERIFY(!page->target()->isActive());
        const bool isShared = Program::pageOf(opened)->context() == page->context();
        QCOMPARE(isShared, kind == EntryKind::Profile);
    }

    // Between the places of one window, and from it to a new one. The one that is shown first
    // has been used already, or not.
    void linkInAnotherPlace_data()
    {
        QTest::addColumn<EntryKind>("from");
        QTest::addColumn<QString>("name");
        QTest::addColumn<bool>("used");
        QTest::addColumn<bool>("inNewWindow");
        for (const bool inNewWindow : {false, true}) {
            const char *where = inNewWindow ? "new" : "same";
            QTest::addRow("No profile to Guest, %s window", where)
                    << EntryKind::NoProfile << u"Guest"_s << false << inNewWindow;
            QTest::addRow("Guest to No profile, %s window", where)
                    << EntryKind::Guest << u"No profile"_s << false << inNewWindow;
            QTest::addRow("profile to Guest, %s window", where)
                    << EntryKind::Profile << u"Guest"_s << false << inNewWindow;
            QTest::addRow("No profile to an unlocked profile, %s window", where)
                    << EntryKind::NoProfile << u"home"_s << true << inNewWindow;
        }
        QTest::newRow("profile to No profile with a page")
                << EntryKind::Profile << u"No profile"_s << true << false;
    }
    void linkInAnotherPlace()
    {
        QFETCH(EntryKind, from);
        QFETCH(QString, name);
        QFETCH(bool, used);
        QFETCH(bool, inNewWindow);
        Program &p = *m_program;
        BrowserWindow *window = openPlace(from);
        QVERIFY(window);
        const QString back = from == EntryKind::NoProfile ? u"No profile"_s
                : from == EntryKind::Guest                ? u"Guest"_s
                                                          : u"home"_s;
        if (used) {
            QVERIFY(Program::choose(window, name));
            if (name == u"home")
                QVERIFY(Program::unlock(window));
            QVERIFY(p.open(window, u"volcano.html"_s, u"Volcanoes"_s));
            QVERIFY(Program::choose(window, back));
        }
        QVERIFY(showLinks(window));
        const QPointer<PageView> page = Program::pageOf(window);
        QVERIFY(openLinkMenu(window));
        QVERIFY(openInPlace(window, name, inNewWindow));
        BrowserWindow *opened = window;
        if (inNewWindow) {
            QTRY_COMPARE(p.windows->windows().size(), 2);
            opened = p.windows->windows().last();
            QVERIFY(Program::isShown(opened));
            QCOMPARE(Program::pageOf(window), page.data());
        }
        QTRY_VERIFY(Program::pageOf(opened) && Program::pageOf(opened) != page);
        // Of the other profile's cookies there is nothing, only what the server set itself.
        QVERIFY(hasArrived(Program::pageOf(opened),
                           used && name != u"No profile" ? u"fromserver=1"_s : QString()));
        QVERIFY(Program::pageOf(opened)->context() != page->context());
        // The first tab was still unused, or its page is still there.
        QCOMPARE(Program::tabsOf(opened)->rowCount(), used && !inNewWindow ? 2 : 1);
        QVERIFY(areLinksThere(page));
        if (!inNewWindow) {
            QTRY_VERIFY(Program::pageOf(window)->hasActiveFocus());
            QVERIFY(Program::choose(window, back));
            QTRY_COMPARE(Program::pageOf(window), page.data());
            QCOMPARE(Program::tabsOf(window)->rowCount(), 1);
        }
    }

    void linkForALockedProfile_data()
    {
        QTest::addColumn<bool>("inNewWindow");
        QTest::newRow("same window") << false;
        QTest::newRow("new window") << true;
    }
    void linkForALockedProfile()
    {
        QFETCH(bool, inNewWindow);
        Program &p = *m_program;
        BrowserWindow *window = openPlace(EntryKind::Guest);
        QVERIFY(window && showLinks(window));
        const QPointer<PageView> page = Program::pageOf(window);
        QVERIFY(openLinkMenu(window));
        QVERIFY(openInPlace(window, u"school"_s, inNewWindow));
        QTRY_COMPARE(p.windows->windows().size(), inNewWindow ? 2 : 1);
        BrowserWindow *opened = p.windows->windows().last();
        QVERIFY(Program::isShown(opened));
        QTRY_COMPARE(passwordInputs(opened->window()).size(), 1);
        QCOMPARE(opened->entries()->profile(), m_school);
        // Nobody else does that where there is no window manager.
        QVERIFY(Program::use(opened));
        QTRY_VERIFY(passwordInputs(opened->window()).first()->hasActiveFocus());
        QVERIFY(areLinksThere(page));
        // A wrong password changes nothing, and nothing was asked for yet.
        QVERIFY(submitUnlock(opened->window(), u"wrong"_s));
        QVERIFY(hasText(opened, u"Wrong password. You can try as often as you like."_s));
        QCOMPARE(p.server.requests(), QStringList());
        QVERIFY(!isWrittenDown(QByteArrayLiteral("by=link")));
        QVERIFY(Program::unlock(opened));
        QVERIFY(hasArrived(Program::pageOf(opened)));
        QCOMPARE(Program::tabsOf(opened)->rowCount(), 1);
        QVERIFY(areLinksThere(page));
        // It was opened once.
        QVERIFY(Program::choose(opened, u"No profile"_s));
        QVERIFY(Program::choose(opened, u"school"_s));
        QTRY_VERIFY(Program::pageOf(opened));
        QCOMPARE(Program::tabsOf(opened)->rowCount(), 1);
        QCOMPARE(p.server.requests().size(), 1);
        // Nobody wrote down where it leads.
        QVERIFY(!isWrittenDown(QByteArrayLiteral("by=link")));
    }

    void leavingTheLockPageForgetsTheLink_data()
    {
        QTest::addColumn<QString>("way");
        QTest::newRow("another place") << u"Guest"_s;
        QTest::newRow("a new profile") << u"Add profile"_s;
    }
    void leavingTheLockPageForgetsTheLink()
    {
        QFETCH(QString, way);
        Program &p = *m_program;
        BrowserWindow *window = openPlace(EntryKind::Guest);
        QVERIFY(window && showLinks(window));
        QVERIFY(openLinkMenu(window));
        QVERIFY(openInPlace(window, u"school"_s, false));
        QTRY_COMPARE(passwordInputs(window->window()).size(), 1);
        if (way == u"Guest") {
            QVERIFY(Program::choose(window, way));
            QTRY_VERIFY(areLinksThere(Program::pageOf(window)));
        } else {
            QVERIFY(Program::press(window, way));
            QTRY_COMPARE(passwordInputs(window->window()).size(), 2);
        }
        QVERIFY(Program::choose(window, u"school"_s));
        QVERIFY(Program::unlock(window));
        QVERIFY(Program::hasNewTab(window));
        QTest::qWait(500);
        QVERIFY(Program::hasNewTab(window));
        QCOMPARE(p.server.requests(), QStringList());
    }

    // What a click wouldn't follow can't be opened or copied from the menu either.
    void linksThatLeadNowhere_data()
    {
        QTest::addColumn<int>("y");
        QTest::newRow("Wakaba's own page") << 145;
        QTest::newRow("script") << 195;
        QTest::newRow("file") << 245;
    }
    void linksThatLeadNowhere()
    {
        QFETCH(int, y);
        BrowserWindow *window = openPlace(EntryKind::NoProfile);
        QVERIFY(window && showLinks(window));
        QVERIFY(openLinkMenu(window, y));
        QVERIFY(!Window(window->window()).menuEntry(u"Open in new tab"_s));
        QVERIFY(!Window(window->window()).menuEntry(u"Copy link"_s));
        QTest::keyClick(window->window(), Qt::Key_Escape);
    }
};

WAKABA_BROWSER_TEST_MAIN(TestWindows)
#include "tst_windows.moc"
