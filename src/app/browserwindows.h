// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "openwindows.h"

#include <QQmlComponent>
#include <QQmlEngine>
#include <QShortcut>
#include <QUrl>

class QQuickWindow;

namespace wakaba {

class Engine;
class BrowsingContext;

// Makes the browser windows of the program and does what their menus want of it. The
// engine has to run longer.
class BrowserWindows : public QObject
{
    Q_OBJECT

public:
    explicit BrowserWindows(Engine *engine, QObject *parent = nullptr);

    // Opens a window without a profile, with this page unless the address is empty. Its
    // pages share nothing with those of other windows. Null when it can't be made.
    QQuickWindow *open(const QUrl &address = {}, const QUrl &otherAddress = {});

    // A new guest session, never shared with another window.
    QQuickWindow *openGuest(const QUrl &address = {});

    OpenWindows *windows() { return &m_windows; }

private slots:
    void openEmpty();
    void openEmptyGuest();

private:
    QQuickWindow *openWindow(BrowsingContext *context, bool guest, const QUrl &address,
                             const QUrl &otherAddress = {});

    Engine *m_engine;
    QQmlEngine m_qml;
    QQmlComponent m_component;
    // After the rest, which the windows need until they are gone.
    OpenWindows m_windows;
    // Of the whole program: that of a window doesn't work while a menu is open.
    QShortcut m_quit;
};

} // namespace wakaba
