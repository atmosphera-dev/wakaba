// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "alloyprofilebackend.h"
#include "browserwindows.h"
#include "profilewindowfortests.h"
#include "windowtabs.h"

#include <QQmlContext>
#include <QQmlProperty>
#include <QTemporaryDir>

// The windows of the program with password profiles of its own, all of it real.
namespace wakaba {

class Program
{
public:
    explicit Program(Engine &engine) : m_engine(engine) { start(); }
    ~Program()
    {
        windows->sessions()->lockAll(ProfileSession::LockReason::Sleep);
        if (!allLock())
            qWarning("A profile is still open");
        windows.reset();
    }

    // Like ending the program and starting it again.
    void start()
    {
        windows.reset();
        windows = std::make_unique<BrowserWindows>(&m_engine, folder.path());
        allClosed = std::make_unique<QSignalSpy>(windows.get(), &BrowserWindows::allClosed);
    }

    // One that is locked, as if it was made earlier. Null when that fails.
    QUuid addProfile(const QString &handle, const QString &icon = u"open-book"_s) const
    {
        QSignalSpy finished(windows->sessions(), &ProfileSessions::createFinished);
        QString text = password;
        windows->sessions()->create(handle, ProfilePicture::icon(icon), Password::take(text));
        // No window has it, so it is locked by itself.
        if (!waitFor([&] { return finished.size() == 1; }, profilePatience))
            return {};
        const auto id = finished.first().at(1).toUuid();
        return waitFor([&] { return state(id) == ProfileSession::State::Locked; }, profilePatience)
                ? id
                : QUuid();
    }

    ProfileSession::State state(const QUuid &id) const
    {
        const ProfileSession *session = windows->sessions()->session(id);
        return session ? session->state() : ProfileSession::State::Locking;
    }
    bool isUnlocked(const QUuid &id) const { return state(id) == ProfileSession::State::Unlocked; }
    bool becomesLocked(const QUuid &id) const
    {
        return waitFor([&] { return state(id) == ProfileSession::State::Locked; }, profilePatience);
    }
    bool allLock() const
    {
        return waitFor([this] { return windows->sessions()->allLocked(); }, profilePatience);
    }

    // Shown and ready to be used, with this address in what is selected.
    static bool isShown(const BrowserWindow *window)
    {
        return window && QTest::qWaitForWindowExposed(window->window());
    }
    // A click does that, but not one from a test.
    static bool use(const BrowserWindow *window)
    {
        window->window()->requestActivate();
        return QTest::qWaitFor([&] { return window->window()->isActive(); }, patience);
    }
    // As the kid does it on the lock page.
    static bool unlock(const BrowserWindow *window, const QString &text = password)
    {
        return use(window) && waitFor([&] { return passwordInputs(window->window()).size() == 1; })
                && submitUnlock(window->window(), text)
                && waitFor([&] { return pageOf(window) != nullptr; }, profilePatience);
    }
    static PageView *pageOf(const BrowserWindow *window)
    {
        return window->window()->property("view").value<PageView *>();
    }
    // Nothing was opened yet: there is no page, or the one that new tabs of a profile begin with.
    static bool hasNewTab(const BrowserWindow *window)
    {
        const PageView *view = pageOf(window);
        return view && (view->isEmpty() || view->isStartPage());
    }
    static WindowTabs *tabsOf(const BrowserWindow *window)
    {
        return window->window()->property("tabs").value<WindowTabs *>();
    }
    bool open(const BrowserWindow *window, const QString &page, const QString &title)
    {
        PageView *view = pageOf(window);
        if (!view)
            return false;
        view->open(server.address(page));
        return waitFor([&] { return view->title() == title && !view->isLoading(); }, 90000);
    }
    // The place with this name in the bar.
    static bool choose(const BrowserWindow *window, const QString &name)
    {
        return use(window) && Window(window->window()).choosePlace(name);
    }
    static bool press(const BrowserWindow *window, const QString &label)
    {
        const Window shown(window->window());
        const QQuickItem *button = shown.itemWith("label", label);
        if (!button || !use(window))
            return false;
        shown.click(button);
        return true;
    }

    // One of the pages behind the settings of a profile.
    static bool openSettingsOf(const BrowserWindow *window, const QString &row)
    {
        return press(window, u"Settings"_s) && pressControl(window, row);
    }
    // What a screen reader calls it; a switch has its text beside it.
    static QQuickItem *control(const BrowserWindow *window, const QString &name)
    {
        return findItem(window->window()->contentItem(), [&](QQuickItem *item) {
            return item->inherits("QQuickAbstractButton")
                    && QQmlProperty(item, u"Accessible.name"_s, qmlContext(item)).read() == name;
        });
    }
    static bool pressControl(const BrowserWindow *window, const QString &name)
    {
        QQuickItem *found = nullptr;
        if (!use(window) || !waitFor([&] { return (found = control(window, name)); }))
            return false;
        // It gets its place when it is drawn.
        window->window()->grabWindow();
        Window(window->window()).click(found);
        return true;
    }

    // Native I/O may outlive an unfinished lock.
    static constexpr int profilePatience = 60000;
    static inline const QString password = QStringLiteral("a trial");

private:
    Engine &m_engine;

public:
    // Before start() needs it.
    QTemporaryDir folder;
    PageServer server;
    std::unique_ptr<BrowserWindows> windows;
    std::unique_ptr<QSignalSpy> allClosed;
};

} // namespace wakaba
