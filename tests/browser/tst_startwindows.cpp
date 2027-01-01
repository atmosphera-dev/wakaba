// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profilewindowfortests.h"

#include "alloyprofilebackend.h"
#include "browserwindows.h"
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

} // namespace

class TestStartWindows : public QObject
{
    Q_OBJECT

public:
    explicit TestStartWindows(Engine &engine) : m_engine(engine) { }

private:
    bool provisionProfile()
    {
        const BrowserWindow *opened = m_windows->openInitial();
        QQuickWindow *window = opened ? opened->window() : nullptr;
        if (!window || !QTest::qWaitForWindowExposed(window)
            || !beginProfile(window, u"Volcano"_s, u"startup-test"_s))
            return false;
        if (!waitFor([&] { return opened->entries()->usedContext(); }))
            return false;
        m_windows->sessions()->lockAll(ProfileSession::LockReason::Closing);
        if (!waitFor([&] { return m_windows->sessions()->allLocked(); }, profilePatience))
            return false;
        // A new registry and new sessions, not a raised, previously unlocked window.
        m_windows.reset();
        m_windows = std::make_unique<BrowserWindows>(&m_engine, m_directory->path());
        return true;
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
        m_windows->sessions()->lockAll(ProfileSession::LockReason::Sleep);
        QVERIFY(waitFor([&] { return m_windows->sessions()->allLocked(); }, profilePatience));
        m_windows.reset();
        m_directory.reset();
        QTRY_VERIFY_WITH_TIMEOUT(pageProcesses().size() <= 1, patience);
    }

    void emptyRegistryStartsWithTheWelcomePage()
    {
        const BrowserWindow *opened = m_windows->openInitial();
        QVERIFY(opened);
        QVERIFY(QTest::qWaitForWindowExposed(opened->window()));
        QVERIFY(opened->isWelcoming());
        QCOMPARE(opened->entries()->kind(), WindowEntries::NoProfile);
        QTRY_VERIFY(Window(opened->window()).button(u"Create a profile"_s));
        QTRY_VERIFY(Window(opened->window()).button(u"Create a profile"_s)->hasActiveFocus());
        QVERIFY(!Window(opened->window()).itemWith("label", u"Lock all"_s));
    }

    void existingRegistryStartsLocked()
    {
        QVERIFY(provisionProfile());
        BrowserWindow *opened = m_windows->openInitial();
        QVERIFY(opened);
        QQuickWindow *window = opened->window();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QVERIFY(!opened->isWelcoming());
        QCOMPARE(opened->entries()->kind(), WindowEntries::Profile);
        QVERIFY(opened->controller()->isLocked());
        QVERIFY(m_windows->sessions()->allLocked());
        QCOMPARE(opened->entries()->selectedEntry(), 0);
        QVERIFY(!shownOwner(window));
        QVERIFY(!m_engine.profiles()->context(opened->controller()->selected()));
        QVERIFY(Window(window).button(u"Unlock Volcano"_s));
        auto *lockAll = Window(window).itemWith("label", u"Lock all"_s);
        QVERIFY(lockAll && !lockAll->isEnabled());
        QVERIFY(!Window(window).itemWith("label", u"Settings"_s));
        window->requestActivate();
        QTRY_VERIFY(window->isActive());
        QTest::keyClick(window, Qt::Key_F10);
        QTRY_VERIFY(!menuTexts(window).isEmpty());
        QCOMPARE(menuTexts(window), QStringList({u"New window"_s, u"About Wakaba"_s, u"Quit"_s}));
        QTest::keyClick(window, Qt::Key_Escape);
    }

    void explicitAddressNeverUnlocksOrOpensProfiles()
    {
        QVERIFY(provisionProfile());
        const QUrl first = m_server.address(u"volcano.html"_s);
        const QUrl otherwise = m_server.address(u"strict.html"_s);
        const BrowserWindow *opened = m_windows->openInitial(first, otherwise);
        QVERIFY(opened);
        QVERIFY(QTest::qWaitForWindowExposed(opened->window()));
        QVERIFY(!opened->isWelcoming());
        QCOMPARE(opened->entries()->kind(), WindowEntries::NoProfile);
        auto *view = Window(opened->window()).view;
        QVERIFY(waitFor([&] { return view->title() == u"Volcanoes" && !view->isLoading(); }));
        QCOMPARE(view->address(), first);
        QVERIFY(m_windows->sessions()->allLocked());
        QCOMPARE(opened->entries()->rowCount(), 1);
    }

    void lockAllTracksAnotherProfilesState()
    {
        BrowserWindow *opened = m_windows->openInitial();
        QVERIFY(opened);
        QQuickWindow *window = opened->window();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QVERIFY(beginProfile(window, u"Volcano"_s, u"startup-test"_s));
        ProfilesController *controller = opened->controller();
        ProfileSessions *sessions = m_windows->sessions();
        QVERIFY(waitFor([&] { return opened->entries()->usedContext(); }));
        const QUuid first = controller->selected();
        auto *add = Window(window).itemWith("label", u"Add profile"_s);
        QVERIFY(add);
        Window(window).click(add);
        QVERIFY(waitFor([&] { return passwordInputs(window).size() == 2; }));
        auto *handle = handleField(window);
        QVERIFY(handle);
        typeInto(handle, u"School"_s);
        QVERIFY(confirmPasswordWarning(window));
        const auto inputs = passwordInputs(window);
        typeInto(inputs.first(), u"startup-test"_s);
        typeInto(inputs.last(), u"startup-test"_s);
        QTest::keyClick(window, Qt::Key_Return);
        QVERIFY(waitFor(
                [&] { return controller->selected() != first && !controller->isLocked(); }));
        const QUuid second = controller->selected();
        QVERIFY(sessions->session(second)->lock(ProfileSession::LockReason::Kid));
        QVERIFY(waitFor(
                [&] { return sessions->session(second)->state() == ProfileSession::State::Locked; },
                profilePatience));
        QVERIFY(controller->isLocked());
        QVERIFY(controller->canLockAll());
        auto *lockAll = Window(window).itemWith("label", u"Lock all"_s);
        QVERIFY(lockAll && lockAll->isEnabled());
        QVERIFY(!Window(window).itemWith("label", u"Settings"_s));
        QVERIFY(sessions->session(first)->lock(ProfileSession::LockReason::Kid));
        QVERIFY(waitFor([&] { return sessions->allLocked(); }, profilePatience));
        QVERIFY(!controller->canLockAll());
        QTRY_VERIFY(lockAll->isVisible() && !lockAll->isEnabled());
        QCOMPARE(controller->selected(), second);
        // An unselected profile unlocking must restore the action, too.
        QString password = u"startup-test"_s;
        QVERIFY(sessions->session(first)->unlock(Password::take(password)));
        m_windows->holders()->expect(opened->entries()->window(), first);
        QVERIFY(waitFor([&] {
            return sessions->session(first)->state() == ProfileSession::State::Unlocked;
        }));
        QTRY_VERIFY(lockAll->isVisible() && lockAll->isEnabled());
        QCOMPARE(controller->selected(), second);
        Window(window).click(lockAll);
        QVERIFY(waitFor([&] { return sessions->allLocked(); }));
        QTRY_VERIFY(lockAll->isVisible() && !lockAll->isEnabled());
    }

private:
    Engine &m_engine;
    PageServer m_server;
    std::unique_ptr<QTemporaryDir> m_directory;
    std::unique_ptr<BrowserWindows> m_windows;
};

WAKABA_BROWSER_TEST_MAIN(TestStartWindows)
#include "tst_startwindows.moc"
