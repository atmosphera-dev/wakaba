// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "browserwindow.h"
#include "computersettings.h"
#include "entryclosing.h"
#include "forgetting.h"
#include "openentries.h"
#include "profileholders.h"
#include "profilesessions.h"
#include "startpages.h"
#include "startaddress.h"

#include <QPointer>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QShortcut>
#include <QUrl>

#include <memory>

class QWindow;

namespace wakaba {

class Engine;

// The windows of the program and what they share: the profiles, what is open where, and how
// that is closed. The engine has to run longer.
class BrowserWindows : public QObject
{
    Q_OBJECT

public:
    explicit BrowserWindows(Engine *engine, QObject *parent = nullptr);
    BrowserWindows(Engine *engine, const QString &profileDirectory, QObject *parent = nullptr);
    ~BrowserWindows() override;

    // Where the profiles of the user are.
    static QString usualFolder();

    // The first window: without a profile if there is an address, else the page to unlock the
    // first profile, or the welcome page while there is none. All of them return null when the
    // window can't be made.
    BrowserWindow *openInitial(const QUrl &address = {}, const QUrl &otherAddress = {});
    // Null also when there is no such place.
    BrowserWindow *openInitial(const StartAddress &start);
    // What another start of the program wants: a new tab where the kid was last, or a window
    // if there is nothing to show, and in front of everything else. Later while it is not sure
    // that the windows stay. settled() follows, unless the program ends. A place that is asked
    // for becomes the selected one; where that can't be, it gets a window of its own.
    Answer openFromOutside(const StartAddress &start, const QByteArray &activation = {});
    // A window with one of its places selected, and with this address there unless it is empty.
    BrowserWindow *open(EntryKind kind = EntryKind::NoProfile, const QUuid &profile = {},
                        const QUrl &address = {}, const QUrl &otherAddress = {});
    // One with this place selected, and a link that opens there. If that is a locked profile,
    // it waits there until the kid has unlocked it.
    BrowserWindow *openLink(EntryKind kind, const QUuid &profile, const QUrl &address);
    // One with the same place as in another window.
    BrowserWindow *openAs(const BrowserWindow &other);

    // What "New window" does in the window that was used last.
    BrowserWindow *openAnother();

    // In the order in which they were opened.
    const QList<BrowserWindow *> &windows() const { return m_windows; }

    ProfileSessions *sessions() { return &m_sessions; }
    OpenEntries *entries() { return &m_entries; }
    ProfileHolders *holders() { return &m_holders; }
    EntryClosing *closing() { return &m_closing; }
    Forgetting *forgetting() { return &m_forgetting; }
    // Kept beside the list of the profiles.
    ComputerSettings *computer() { return &m_computer; }

public slots:
    void quit() { m_closing.quit(); }

signals:
    void allClosed();
    // See openFromOutside().
    void settled();

private:
    // A window for this place, where the address opens, perhaps after unlocking.
    BrowserWindow *openIn(const Place &place, const StartAddress &start);
    BrowserWindow *add(std::unique_ptr<BrowserWindow> window, bool welcoming);
    std::unique_ptr<BrowserWindow> make();
    void close(WindowId window);
    void remove(BrowserWindow *window);
    void noteUsed(const QWindow *window);
    BrowserWindow *lastUsed() const;

    ProfileRegistry m_registry;
    ProfileSessions m_sessions;
    OpenEntries m_entries;
    ProfileHolders m_holders;
    EntryClosing m_closing;
    ComputerSettings m_computer;
    StartPages m_startPages;
    QQmlEngine m_qml;
    Forgetting m_forgetting;
    QQmlComponent m_component;
    ProfileSettingsStore &m_settings;
    QList<BrowserWindow *> m_windows;
    QPointer<BrowserWindow> m_used;
    // Of the whole program: that of a window doesn't work while a menu is open.
    QShortcut m_quit;
};

} // namespace wakaba
