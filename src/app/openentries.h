// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QUuid>

#include <functional>

namespace wakaba {

class BrowsingContext;

// Numbers that are never used again. Zero is none.
using EntryId = qint64;
using WindowId = qint64;

enum class EntryKind { NoProfile, Guest, Profile };

// One place of the bar that is open in one window, with tabs of its own there.
struct Entry
{
    EntryId id = 0;
    WindowId window = 0;
    EntryKind kind = EntryKind::NoProfile;
    // Null for the other kinds.
    QUuid profile;
    QPointer<BrowsingContext> context;
};

// Where the entries get their contexts.
struct EntryContexts
{
    // A new one each time. It ends with its entry, after the last of its pages.
    std::function<BrowsingContext *()> noProfile;
    std::function<BrowsingContext *()> guest;
    // The one that all entries of an unlocked profile share. Null unless it can be used.
    std::function<BrowsingContext *(const QUuid &profile)> profile;
};

// All that is open in the windows of the program. This is the only place that knows it: a
// profile is held by a window exactly as long as there is an entry for both.
class OpenEntries : public QObject
{
    Q_OBJECT

public:
    enum class End {
        // The kid closed it, or its window.
        Closed,
        // Its profile is locked, or was locked by something else.
        Locked,
    };

    explicit OpenEntries(EntryContexts contexts, QObject *parent = nullptr);

    // A new window begins with No profile, which stays as long as the window.
    WindowId addWindow();
    void removeWindow(WindowId window);
    const QList<WindowId> &windows() const { return m_windows; }

    // Opens a place in a window, unless it is open there already. Returns zero for a profile
    // that is locked.
    EntryId open(WindowId window, EntryKind kind, const QUuid &profile = {});
    // Ends entries together: none is there any more when the first one is said to have ended.
    // Not No profile, which only ends with its window.
    void end(const QList<EntryId> &entries, End how);
    // To be called when a profile may have been locked or unlocked. Ends its entries in all
    // windows if they can't be used any more.
    void profileChanged(const QUuid &profile);
    // The same when it was deleted: there is no such place any more.
    void profileRemoved(const QUuid &profile);

    const Entry *entry(EntryId id) const;
    // In the order in which they were opened.
    QList<Entry> inWindow(WindowId window) const;
    QList<Entry> ofProfile(const QUuid &profile) const;
    bool isHeld(const QUuid &profile) const { return !ofProfile(profile).isEmpty(); }

signals:
    void opened(const wakaba::Entry &entry);
    // Still there, but its pages have to go now.
    void ending(const wakaba::Entry &entry);
    void ended(const wakaba::Entry &entry, wakaba::OpenEntries::End how);
    // It was unlocked, and can be opened.
    void available(const QUuid &profile);
    void removed(const QUuid &profile);

private:
    void take(const QList<Entry> &entries, End how);

    const EntryContexts m_contexts;
    QList<WindowId> m_windows;
    QList<Entry> m_entries;
    // What the contexts of No profile and Guest end with.
    QHash<EntryId, QObject *> m_ends;
    qint64 m_last = 0;
};

} // namespace wakaba
