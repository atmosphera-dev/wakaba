// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profilewindowfortests.h"

#include "alloyprofilebackend.h"
#include "browserwindows.h"
#include "profilewindows.h"
#include "windowtabs.h"

#include <QAccessible>
#include <QRegularExpression>
#include <QTemporaryDir>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

// Native I/O may outlive an initial unfinished-lock answer.
constexpr int profilePatience = 60000;

QStringList menuTexts(QQuickWindow *window)
{
    QStringList texts;
    findItem(window->contentItem(), [&](QQuickItem *item) {
        if (item->inherits("QQuickMenuItem"))
            texts.append(item->property("text").toString());
        return false;
    });
    return texts;
}

bool chooseProfiles(QQuickWindow *window, bool byReader)
{
    window->requestActivate();
    if (!QTest::qWaitFor([&] { return window->isActive(); }, patience))
        return false;
    QTest::keyClick(window, Qt::Key_F10);
    const QString text = u"Password profiles"_s;
    if (!QTest::qWaitFor([&] { return menuTexts(window).contains(text); }, patience))
        return false;
    if (byReader) {
        auto *item = Window(window).itemWith("text", text);
        auto *accessible = item ? QAccessible::queryAccessibleInterface(item) : nullptr;
        auto *action = accessible ? accessible->actionInterface() : nullptr;
        const auto press = QAccessibleActionInterface::pressAction();
        if (!action || !action->actionNames().contains(press))
            return false;
        action->doAction(press);
    } else {
        const auto index = menuTexts(window).indexOf(text);
        for (qsizetype i = 0; i < index; ++i)
            QTest::keyClick(window, Qt::Key_Down);
        QTest::keyClick(window, Qt::Key_Return);
    }
    return QTest::qWaitFor([&] { return menuTexts(window).isEmpty(); }, patience);
}

} // namespace

class TestStartWindows : public QObject
{
    Q_OBJECT

public:
    explicit TestStartWindows(Engine &engine) : m_engine(engine) { }

private:
    bool provisionProfile()
    {
        QQuickWindow *window = m_windows->openProfiles();
        if (!window || !QTest::qWaitForWindowExposed(window)
            || !beginProfile(window, u"Volcano"_s, u"startup-test"_s))
            return false;
        auto *profiles = m_windows->profiles();
        if (!waitFor(
                    [&] { return profiles->hasProfiles() && !profiles->controller()->isLocked(); }))
            return false;
        profiles->sessions()->lockAll(ProfileSession::LockReason::Closing);
        if (!waitFor([&] { return profiles->sessions()->allLocked(); }, profilePatience))
            return false;
        // A new registry and new sessions, not a raised, previously unlocked window.
        m_windows.reset();
        m_windows = std::make_unique<BrowserWindows>(&m_engine, m_directory->path());
        return true;
    }

    QQuickWindow *profilesWindow() const
    {
        for (QWindow *window : m_windows->windows()->windows()) {
            if (window->property("controller").value<ProfilesController *>())
                return qobject_cast<QQuickWindow *>(window);
        }
        return nullptr;
    }

private slots:
    void init()
    {
        QTest::failOnWarning(QRegularExpression(u".*TypeError.*"_s));
        QTest::failOnWarning(QRegularExpression(u".*No such signal.*"_s));
        m_directory = std::make_unique<QTemporaryDir>();
        QVERIFY(m_directory->isValid());
        m_windows = std::make_unique<BrowserWindows>(&m_engine, m_directory->path());
    }

    void cleanup()
    {
        m_windows->profiles()->sessions()->lockAll(ProfileSession::LockReason::Sleep);
        QVERIFY(waitFor([&] { return m_windows->profiles()->sessions()->allLocked(); },
                        profilePatience));
        m_windows.reset();
        m_directory.reset();
        QTRY_VERIFY_WITH_TIMEOUT(pageProcesses().size() <= 1, patience);
    }

    void emptyRegistryStartsWithoutAProfile()
    {
        auto *window = m_windows->openInitial();
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QVERIFY(window->property("context").value<BrowsingContext *>());
        QVERIFY(!window->property("guest").toBool());
        QVERIFY(Window(window).button(u"No profile"_s));
        QVERIFY(!profilesWindow());
    }

    void existingRegistryStartsLocked()
    {
        QVERIFY(provisionProfile());
        auto *window = m_windows->openInitial();
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QCOMPARE(window, profilesWindow());
        auto *profiles = m_windows->profiles();
        QVERIFY(profiles->controller()->isLocked());
        QVERIFY(profiles->sessions()->allLocked());
        QCOMPARE(profiles->browsing()->rowCount(), 0);
        QVERIFY(!window->property("currentOwner").value<QObject *>());
        QVERIFY(!m_engine.profiles()->context(profiles->controller()->selected()));
        QVERIFY(Window(window).button(u"Unlock Volcano"_s));
        QVERIFY(!Window(window).button(u"Lock all"_s));
        QVERIFY(!Window(window).itemWith("label", u"Settings"_s));
        QTest::keyClick(window, Qt::Key_F10);
        QTRY_VERIFY(!menuTexts(window).isEmpty());
        QVERIFY(!menuTexts(window).contains(u"Password profiles"_s));
        QVERIFY(!menuTexts(window).contains(u"Settings"_s));
        QTest::keyClick(window, Qt::Key_Escape);
    }

    void explicitAddressNeverUnlocksOrOpensProfiles()
    {
        QVERIFY(provisionProfile());
        const QUrl first = m_server.address(u"volcano.html"_s);
        const QUrl otherwise = m_server.address(u"strict.html"_s);
        auto *window = m_windows->openInitial(first, otherwise);
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QVERIFY(!profilesWindow());
        QVERIFY(!window->property("guest").toBool());
        QVERIFY(window->property("context").value<BrowsingContext *>());
        QCOMPARE(window->property("address").toUrl(), first);
        QCOMPARE(window->property("otherAddress").toUrl(), otherwise);
        auto *view = window->property("view").value<PageView *>();
        QVERIFY(view);
        QVERIFY(waitFor([&] { return view->title() == u"Volcanoes" && !view->isLoading(); }));
        QCOMPARE(view->address(), first);
        QVERIFY(m_windows->profiles()->sessions()->allLocked());
        QCOMPARE(m_windows->profiles()->browsing()->rowCount(), 0);
    }

    void menuOpensOrRaisesOneProfilesWindow_data()
    {
        QTest::addColumn<bool>("guest");
        QTest::addColumn<bool>("reader");
        QTest::newRow("no-profile-keyboard") << false << false;
        QTest::newRow("no-profile-reader") << false << true;
        QTest::newRow("guest-keyboard") << true << false;
        QTest::newRow("guest-reader") << true << true;
    }

    void menuOpensOrRaisesOneProfilesWindow()
    {
        QFETCH(bool, guest);
        QFETCH(bool, reader);
        auto *from = guest ? m_windows->openGuest() : m_windows->open();
        QVERIFY(from);
        QVERIFY(QTest::qWaitForWindowExposed(from));
        QVERIFY(chooseProfiles(from, reader));
        QTRY_VERIFY(profilesWindow());
        QPointer<QQuickWindow> profiles = profilesWindow();
        QVERIFY(QTest::qWaitForWindowExposed(profiles));
        QVERIFY(Window(profiles).button(u"Create a profile"_s));
        QCOMPARE(m_windows->windows()->windows().size(), 2);
        QVERIFY(chooseProfiles(from, !reader));
        QCOMPARE(profilesWindow(), profiles.data());
        QCOMPARE(m_windows->windows()->windows().size(), 2);
        auto *other = guest ? m_windows->open() : m_windows->openGuest();
        QVERIFY(other);
        QVERIFY(QTest::qWaitForWindowExposed(other));
        QVERIFY(chooseProfiles(other, reader));
        QCOMPARE(profilesWindow(), profiles.data());
        QCOMPARE(m_windows->windows()->windows().size(), 3);
        QTRY_VERIFY(profiles->isActive());
    }

    void raisingKeepsTheUnlockedOwner()
    {
        auto *window = m_windows->openProfiles();
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QVERIFY(beginProfile(window, u"Volcano"_s, u"startup-test"_s));
        auto *profiles = m_windows->profiles();
        QVERIFY(waitFor(
                [&] { return profiles->hasProfiles() && !profiles->controller()->isLocked(); }));
        QTRY_VERIFY(window->property("currentOwner").value<QObject *>());
        const QPointer<QObject> owner = window->property("currentOwner").value<QObject *>();
        const QVariant generation = owner->property("generation");
        auto *tabs = window->property("tabs").value<WindowTabs *>();
        QVERIFY(tabs);
        tabs->add();
        const int rows = tabs->rowCount();
        const QPointer<BrowsingContext> context =
                m_engine.profiles()->context(profiles->controller()->selected());
        auto *other = m_windows->openGuest();
        QVERIFY(other);
        QVERIFY(QTest::qWaitForWindowExposed(other));
        QVERIFY(chooseProfiles(other, false));
        QCOMPARE(profilesWindow(), window);
        QCOMPARE(window->property("currentOwner").value<QObject *>(), owner.data());
        QCOMPARE(owner->property("generation"), generation);
        QCOMPARE(window->property("tabs").value<WindowTabs *>(), tabs);
        QCOMPARE(tabs->rowCount(), rows);
        QCOMPARE(m_engine.profiles()->context(profiles->controller()->selected()), context.data());
        QVERIFY(!profiles->controller()->isLocked());
    }

    void lockAllTracksAnotherProfilesState()
    {
        auto *window = m_windows->openProfiles();
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QVERIFY(beginProfile(window, u"Volcano"_s, u"startup-test"_s));
        auto *profiles = m_windows->profiles();
        auto *controller = profiles->controller();
        QVERIFY(waitFor([&] { return profiles->hasProfiles() && !controller->isLocked(); }));
        const QUuid first = controller->selected();
        auto *add = Window(window).itemWith("label", u"Add profile"_s);
        QVERIFY(add);
        Window(window).click(add);
        QVERIFY(waitFor([&] { return passwordInputs(window).size() == 2; }));
        auto *handle = Window(window).itemWith("label", u"Handle"_s);
        QVERIFY(handle);
        typeInto(handle, u"School"_s);
        const auto inputs = passwordInputs(window);
        typeInto(inputs.first(), u"startup-test"_s);
        typeInto(inputs.last(), u"startup-test"_s);
        QTest::keyClick(window, Qt::Key_Return);
        QVERIFY(waitFor(
                [&] { return controller->selected() != first && !controller->isLocked(); }));
        const QUuid second = controller->selected();
        QVERIFY(profiles->sessions()->session(second)->lock(ProfileSession::LockReason::Kid));
        QVERIFY(waitFor(
                [&] {
                    return profiles->sessions()->session(second)->state()
                            == ProfileSession::State::Locked;
                },
                profilePatience));
        QVERIFY(controller->isLocked());
        QVERIFY(controller->canLockAll());
        QVERIFY(Window(window).button(u"Lock all"_s));
        QVERIFY(!Window(window).itemWith("label", u"Settings"_s));
        QVERIFY(profiles->sessions()->session(first)->lock(ProfileSession::LockReason::Kid));
        QVERIFY(waitFor([&] { return profiles->sessions()->allLocked(); }, profilePatience));
        QVERIFY(!controller->canLockAll());
        QTRY_VERIFY(!Window(window).button(u"Lock all"_s));
        QCOMPARE(controller->selected(), second);
        // An unselected profile unlocking must restore the action, too.
        QString password = u"startup-test"_s;
        QVERIFY(profiles->sessions()->session(first)->unlock(Password::take(password)));
        QVERIFY(waitFor([&] {
            return profiles->sessions()->session(first)->state() == ProfileSession::State::Unlocked;
        }));
        QTRY_VERIFY(Window(window).button(u"Lock all"_s));
        QCOMPARE(controller->selected(), second);
        Window(window).click(Window(window).button(u"Lock all"_s));
        QVERIFY(waitFor([&] { return profiles->sessions()->allLocked(); }));
        QTRY_VERIFY(!Window(window).button(u"Lock all"_s));
    }

private:
    Engine &m_engine;
    PageServer m_server;
    std::unique_ptr<QTemporaryDir> m_directory;
    std::unique_ptr<BrowserWindows> m_windows;
};

WAKABA_BROWSER_TEST_MAIN(TestStartWindows)
#include "tst_startwindows.moc"
