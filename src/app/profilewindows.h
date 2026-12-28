// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "profilebrowsers.h"
#include "profilescontroller.h"

#include <QObject>
#include <QPointer>
#include <QQmlComponent>

class QQmlEngine;
class QQuickWindow;

namespace wakaba {

class Engine;

// Application-owned services for the one profiles window. Visual delegates
// and closed/reopened windows never own the registry or unlocked sessions.
class ProfileWindows final : public QObject
{
public:
    ProfileWindows(Engine &engine, QQmlEngine &qml, QString directory, QObject *parent = nullptr);
    ~ProfileWindows() override;

    QQuickWindow *open();
    bool hasProfiles() const { return !m_registry.profiles().isEmpty(); }
    ProfilesController *controller() { return &m_controller; }
    ProfileSessions *sessions() { return &m_sessions; }
    ProfileBrowsers *browsing() { return &m_browsing; }

private:
    void dispatchCreate(std::function<void()> work);
    void windowHidden();
    void noteActivity(const QQuickWindow *window);

    ProfileRegistry m_registry;
    ProfileSessions m_sessions;
    ProfilesController m_controller;
    ProfileBrowsers m_browsing;
    QQmlComponent m_component;
    QPointer<QQuickWindow> m_window;
};

} // namespace wakaba
