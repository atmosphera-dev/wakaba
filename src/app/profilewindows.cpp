// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profilewindows.h"

#include "alloyprofilebackend.h"
#include "activitywatcher.h"
#include "engine.h"
#include "frameaction.h"
#include "openwindows.h"

#include <QGuiApplication>
#include <QQuickWindow>

namespace wakaba {

using namespace Qt::StringLiterals;

ProfileWindows::ProfileWindows(Engine &engine, QQmlEngine &qml, QString directory, QObject *parent)
    : QObject(parent),
      m_registry(std::move(directory)),
      m_sessions(m_registry, *engine.profiles()),
      m_controller(m_sessions, *engine.profiles()),
      m_browsing(m_sessions, *engine.profiles(), m_controller),
      m_component(&qml, "Wakaba", "ProfileBrowserWindow")
{
    connect(engine.profiles(), &AlloyProfileBackend::lockedByItself, &m_sessions,
            &ProfileSessions::backendLocked);
    connect(engine.profiles(), &AlloyProfileBackend::changesLost, &m_controller,
            &ProfilesController::noteChangesLost);
    // The kid turns away from Wakaba, perhaps to end the session.
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, engine.profiles(),
            [backend = engine.profiles()](Qt::ApplicationState state) {
                if (state != Qt::ApplicationActive)
                    backend->saveCookies();
            });
    m_controller.setCreateDispatch(
            [this](std::function<void()> work) { dispatchCreate(std::move(work)); });
}

ProfileWindows::~ProfileWindows()
{
    delete m_window.data();
    m_controller.cancelPendingCreate();
    m_sessions.lockAll(ProfileSession::LockReason::Closing);
}

QQuickWindow *ProfileWindows::open()
{
    if (m_window) {
        bringForward(m_window);
        return m_window;
    }
    QObject *object = m_component.createWithInitialProperties({
            {u"controller"_s, QVariant::fromValue(&m_controller)},
            {u"browsing"_s, QVariant::fromValue(&m_browsing)},
    });
    m_window = qobject_cast<QQuickWindow *>(object);
    if (!m_window) {
        qWarning("%s", qPrintable(m_component.errorString()));
        delete object;
        return nullptr;
    }
    const QQuickWindow *opened = m_window;
    new ActivityWatcher(m_window, [this, opened] { noteActivity(opened); }, m_window);
    connect(m_window, &QWindow::visibleChanged, this, [this, opened](bool visible) {
        if (!visible && m_window == opened)
            windowHidden();
    });
    connect(m_window, &QObject::destroyed, this, [this, opened] {
        if (!m_window || m_window == opened)
            windowHidden();
    });
    return m_window;
}

void ProfileWindows::dispatchCreate(std::function<void()> work)
{
    if (!m_window) {
        m_controller.cancelPendingCreate();
        return;
    }
    new FrameAction(m_window, std::move(work));
}

void ProfileWindows::windowHidden()
{
    m_controller.cancelPendingCreate();
    m_window = nullptr;
}

void ProfileWindows::noteActivity(const QQuickWindow *window)
{
    if (m_window == window && m_window->isVisible())
        m_browsing.noteActivity();
}

} // namespace wakaba
