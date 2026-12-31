// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "profilescontroller.h"
#include "startaddress.h"
#include "windowentries.h"

#include <QObject>
#include <QPointer>
#include <QQuickWindow>
#include <QUrl>

class QQmlComponent;

namespace wakaba {

class ComputerSettings;
class EntryClosing;
class ProfileHolders;
class ProfileSessions;
class ProfileSettingsStore;

// One window of the program: what is open in it, how it sees the profiles, and what shows
// both. It closes when it is told to, and not by itself.
class BrowserWindow : public QObject
{
    Q_OBJECT

public:
    // Of the program, for all of its windows.
    struct Shared
    {
        ProfileSessions &sessions;
        ProfileSettingsStore &settings;
        OpenEntries &entries;
        ProfileHolders &holders;
        EntryClosing &closing;
        ComputerSettings &computer;
        QQmlComponent &component;
    };

    explicit BrowserWindow(const Shared &shared, QObject *parent = nullptr);
    ~BrowserWindow() override;

    // Shows it, with what is selected in its entries by then, or with the welcome page over
    // that. Returns false when the window can't be made.
    bool show(bool welcoming);
    // Opens this in what is shown.
    void open(const QUrl &address, const QUrl &otherAddress);
    // When what is shown there was asked for; see StartAddress.
    void noteStarted(qint64 started);
    // The page that says that this text is no address.
    void openNotAnAddress(const QString &text);
    // Selects a place for another program and opens the address there, in the first tab if that is
    // unused. False if that would hide something the kid fills in or is asked.
    bool openIn(const Place &place, const StartAddress &start);
    // A new tab in what is shown, for another program. Without an address only the pages are
    // shown. What the kid is asked or fills in there
    // stays in front. For a locked profile it waits behind the lock page. False if it can't
    // wait there, because the kid is making another profile.
    bool openFromOutside(const StartAddress &start);
    // To the user, wherever it is, also when it was minimized.
    Q_SLOT void bringForward();
    // Ends everything in it. Nobody is asked.
    void leave();

    bool isWelcoming() const;
    QQuickWindow *window() const { return m_window; }
    WindowEntries *entries() { return &m_entries; }
    const WindowEntries *entries() const { return &m_entries; }
    ProfilesController *controller() { return &m_controller; }

signals:
    void newWindowRequested();
    // One with this place, a WindowEntries::Kind, and a link there.
    void linkWindowRequested(int kind, const QVariant &profile, const QUrl &address);
    // It is gone without having been told to leave.
    void lost();

private:
    const Shared m_shared;
    WindowEntries m_entries;
    ProfilesController m_controller;
    QPointer<QQuickWindow> m_window;
};

} // namespace wakaba
