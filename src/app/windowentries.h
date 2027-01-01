// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "contexts.h"
#include "openentries.h"
#include "place.h"
#include "startaddress.h"

#include <QAbstractListModel>
#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

// What is open in one window, and which place of the bar is selected there. A locked profile
// can be selected without being open: its lock page is shown then. A selected profile that is
// not locked is always open, also when it was unlocked in another window.
class WindowEntries : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Each window of the program has one.")
    Q_PROPERTY(qint64 window READ window CONSTANT)
    Q_PROPERTY(Kind kind READ kind NOTIFY selectionChanged)
    // Empty, or null, unless a profile is selected.
    Q_PROPERTY(QString profileId READ profileId NOTIFY selectionChanged)
    Q_PROPERTY(QUuid profile READ profile NOTIFY selectionChanged)
    // The entry that is shown. Zero for a locked profile.
    Q_PROPERTY(qint64 selectedEntry READ selectedEntry NOTIFY selectionChanged)
    Q_PROPERTY(int selectedRow READ selectedRow NOTIFY selectionChanged)
    // Whether links are to be opened in what is selected. For a locked profile they wait until
    // that is unlocked, and are forgotten when the kid chooses another place instead. They are
    // kept nowhere else.
    Q_PROPERTY(bool linkWaiting READ isLinkWaiting NOTIFY linkWaitingChanged)

public:
    // In the order of EntryKind.
    enum Kind { NoProfile, Guest, Profile };
    Q_ENUM(Kind)
    enum Role { EntryIdRole = Qt::UserRole + 1, KindRole, ProfileIdRole, ContextRole };
    Q_ENUM(Role)

    // Adds a window to the entries, which must outlive it, and removes it at the end.
    explicit WindowEntries(OpenEntries &entries, QObject *parent = nullptr);
    ~WindowEntries() override;

    WindowId window() const { return m_window; }

    Kind kind() const { return Kind(m_kind); }
    QString profileId() const;
    QUuid profile() const { return m_profile; }
    EntryId selectedEntry() const;
    int selectedRow() const { return rowOf(selectedEntry()); }

    Q_INVOKABLE void selectNoProfile() { select(EntryKind::NoProfile); }
    // Begins a new session if none is open in this window.
    Q_INVOKABLE void selectGuest() { select(EntryKind::Guest); }
    Q_INVOKABLE void selectProfile(const QUuid &id) { select(EntryKind::Profile, id); }
    void select(EntryKind kind, const QUuid &profile = {});
    // The same for another program. What waits behind a lock page here goes on waiting: it was not
    // the kid who left that.
    void show(const Place &place);
    // The same place as in another window, with tabs of its own.
    void selectAs(const WindowEntries &other) { select(other.m_kind, other.m_profile); }
    // Selects this place and has a link for it.
    Q_INVOKABLE void openLink(Kind kind, const QUuid &profile, const QUrl &address);
    // Links wait for their place, each for its own. When the kid chooses a place, those for all
    // others are forgotten: much later nobody expects them any more.
    //
    // One more for what is selected, or a text that is no address; see StartAddress.
    Q_INVOKABLE void addLink(const QUrl &address, const QUrl &otherwise = {},
                             const QString &notAnAddress = {}, qint64 started = 0);
    // The same for what is selected.
    bool isLinkWaiting() const;
    // For whoever can open them: linkOpened() follows for each, in their order. Nothing happens
    // while the place itself is not open.
    Q_INVOKABLE void openLinks();
    Q_INVOKABLE void forgetLinks();
    // Shows an entry of this window, because it has a question.
    Q_INVOKABLE void show(qint64 entry);
    // Opens an unlocked profile, and goes on with what is selected.
    Q_INVOKABLE void openProfile(const QUuid &id);

    // The profile that is used when the kid uses this window, as its context. Null for No
    // profile and Guest: browsing there keeps no profile from locking.
    BrowsingContext *usedContext() const;
    void noteActivity();

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

signals:
    void selectionChanged();
    void linkWaitingChanged();
    void linkOpened(const QUrl &address, const QUrl &otherwise, const QString &notAnAddress,
                    qint64 started);
    // The entry is still there, but its pages have to go now.
    void retiring(qint64 entry);

private:
    int rowOf(EntryId id) const;
    bool isSelected(const Entry &entry) const;
    void add(const Entry &entry);
    void remove(const Entry &entry, OpenEntries::End how);
    // Goes to No profile if it was selected. What waits for other places goes on waiting.
    void forgetProfile(const QUuid &profile);
    void openSelected();
    void change(const Place &place);
    Place selected() const { return {m_kind, m_profile}; }

    OpenEntries &m_entries;
    QList<Entry> m_rows;
    EntryKind m_kind = EntryKind::NoProfile;
    QUuid m_profile;
    struct Waiting
    {
        Place place;
        StartAddress link;
    };
    QList<Waiting> m_links;
    WindowId m_window = 0;
};

} // namespace wakaba
