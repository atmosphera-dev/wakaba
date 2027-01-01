// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "downloadlist.h"
#include "openentries.h"
#include "profilesessions.h"
#include "profilesettingseditor.h"
#include "siterecordsmodel.h"

#include <QHash>
#include <QPointer>
#include <QStringList>
#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

// Keeps the entries and the locks of the profiles together: what is locked is open nowhere,
// and what is open nowhere is locked. So a profile stays open exactly as long as a window
// holds it. Also has what belongs to a profile while it is open.
class ProfileHolders : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("The program has one.")

public:
    // All of them must outlive this object. To be made before any window, so that it hears of
    // an entry first.
    ProfileHolders(OpenEntries &entries, ProfileSessions &sessions, ProfileSettingsStore &settings,
                   SiteRecords &records, QObject *parent = nullptr);
    ~ProfileHolders() override;

    // A profile is being unlocked, or a new one made, in this window. It opens there, whatever
    // is selected by then.
    void expect(WindowId window, const QUuid &profile);
    void expectNew(WindowId window) { m_expectingNew = window; }

    // To be called when a profile got a context, or lost it. Of the sessions it hears itself.
    void contextChanged(const QUuid &profile) { refresh(profile); }

    // Locks what no window holds any more. It happens by itself a moment later, but then
    // without this reason.
    void lockUnheld(ProfileSession::LockReason reason);
    // The profiles that nobody holds, but that are not locked yet.
    QList<QUuid> unheld() const;

    // One for all windows: with two, one would write back what the other has changed.
    Q_INVOKABLE wakaba::ProfileSettingsEditor *settingsOf(const QString &profile) const;
    // Each window looks at the records of a profile in its own way.
    Q_INVOKABLE wakaba::SiteRecordsModel *recordsOf(qint64 entry) const;

    // What is being saved in an entry, from whoever has its tabs.
    Q_INVOKABLE void watchDownloads(qint64 entry, wakaba::DownloadList *downloads);
    // The names of the files that are being saved from a profile, in all windows.
    Q_INVOKABLE QStringList savingIn(const QString &profile) const;

signals:
    void savingChanged();

private:
    void refresh(const QUuid &profile);
    bool isWanted(const QUuid &profile) const;
    void lockUnheldLater();
    void add(const Entry &entry);
    void retire(const Entry &entry);

    OpenEntries &m_entries;
    ProfileSessions &m_sessions;
    ProfileSettingsStore &m_settings;
    SiteRecords &m_records;
    QMultiHash<QUuid, WindowId> m_expecting;
    WindowId m_expectingNew = 0;
    QHash<QUuid, ProfileSettingsEditor *> m_editors;
    QHash<EntryId, SiteRecordsModel *> m_models;
    QHash<EntryId, QPointer<DownloadList>> m_downloads;
    bool m_willLook = false;
};

} // namespace wakaba
