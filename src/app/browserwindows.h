// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "computersettings.h"
#include "openwindows.h"

#include <QQmlComponent>
#include <QQmlEngine>
#include <QShortcut>
#include <QUrl>

#include <memory>

class QQuickWindow;

namespace wakaba {

class Engine;
class BrowsingContext;
class ProfileWindows;

// Makes the browser windows of the program and does what their menus want of it. The
// engine has to run longer.
class BrowserWindows : public QObject
{
    Q_OBJECT

public:
    explicit BrowserWindows(Engine *engine, QObject *parent = nullptr);
    BrowserWindows(Engine *engine, const QString &profileDirectory, QObject *parent = nullptr);
    ~BrowserWindows() override;

    // Opens a window without a profile, with this page unless the address is empty. Its
    // pages share nothing with those of other windows. Null when it can't be made.
    QQuickWindow *open(const QUrl &address = {}, const QUrl &otherAddress = {});

    // Startup without an address returns to the profiles, if any already exist.
    QQuickWindow *openInitial(const QUrl &address = {}, const QUrl &otherAddress = {});

    // A new guest session, never shared with another window.
    QQuickWindow *openGuest(const QUrl &address = {});

    QQuickWindow *openProfiles();
    ProfileWindows *profiles() { return m_profiles.get(); }
    // Kept beside the list of the profiles.
    ComputerSettings *computer() { return &m_computer; }

    OpenWindows *windows() { return &m_windows; }

private slots:
    void openEmpty();
    void openEmptyGuest();
    void openEmptyProfiles();

private:
    QQuickWindow *openWindow(BrowsingContext *context, bool guest, const QUrl &address,
                             const QUrl &otherAddress = {});

    Engine *m_engine;
    QQmlEngine m_qml;
    QQmlComponent m_component;
    ComputerSettings m_computer;
    std::unique_ptr<ProfileWindows> m_profiles;
    // After the rest, which the windows need until they are gone.
    OpenWindows m_windows;
    // Of the whole program: that of a window doesn't work while a menu is open.
    QShortcut m_quit;
};

} // namespace wakaba
