// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profileholders.h"

#include "contexts.h"
#include "idtext.h"

#include <algorithm>
#include <utility>

namespace wakaba {

using State = ProfileSession::State;

ProfileHolders::ProfileHolders(OpenEntries &entries, ProfileSessions &sessions,
                               ProfileSettingsStore &settings, SiteRecords &records,
                               QObject *parent)
    : QObject(parent),
      m_entries(entries),
      m_sessions(sessions),
      m_settings(settings),
      m_records(records)
{
    connect(&m_entries, &OpenEntries::opened, this, &ProfileHolders::add);
    connect(&m_entries, &OpenEntries::ending, this, &ProfileHolders::retire);
    connect(&m_entries, &OpenEntries::ended, this, &ProfileHolders::lockUnheldLater);
    connect(&m_entries, &OpenEntries::available, this, [this](const QUuid &profile) {
        const auto windows = m_expecting.values(profile);
        m_expecting.remove(profile);
        for (const WindowId window : windows)
            m_entries.open(window, EntryKind::Profile, profile);
    });
    // Before the backend is asked to lock, so nothing of the profile is shown any more then.
    connect(&m_sessions, &ProfileSessions::sessionChanged, this, &ProfileHolders::refresh);
    connect(&m_sessions, &ProfileSessions::createFinished, this, [this] {
        m_expectingNew = 0;
        lockUnheldLater();
    });
    connect(&m_sessions, &ProfileSessions::removeFinished, this,
            [this](ProfileSessions::RemoveResult result, const QUuid &profile) {
                if (result == ProfileSessions::RemoveResult::Removed)
                    m_entries.profileRemoved(profile);
            });
}

ProfileHolders::~ProfileHolders() = default;

void ProfileHolders::expect(WindowId window, const QUuid &profile)
{
    if (!m_expecting.contains(profile, window))
        m_expecting.insert(profile, window);
}

void ProfileHolders::refresh(const QUuid &profile)
{
    const ProfileSession *session = m_sessions.sessionForLock(profile);
    if (!session || session->state() == State::Locked || session->state() == State::Locking)
        m_expecting.remove(profile);
    m_entries.profileChanged(profile);
    lockUnheldLater();
}

bool ProfileHolders::isWanted(const QUuid &profile) const
{
    const auto exists = [this](WindowId window) { return m_entries.windows().contains(window); };
    // Not in the list yet: it is the new one.
    if (!m_sessions.session(profile))
        return exists(m_expectingNew);
    const auto expecting = m_expecting.values(profile);
    return m_entries.isHeld(profile) || std::any_of(expecting.begin(), expecting.end(), exists);
}

QList<QUuid> ProfileHolders::unheld() const
{
    QList<QUuid> result = m_sessions.profilesToLock();
    result.removeIf([this](const QUuid &profile) { return isWanted(profile); });
    return result;
}

void ProfileHolders::lockUnheld(ProfileSession::LockReason reason)
{
    const auto profiles = unheld();
    for (const QUuid &profile : profiles) {
        // One that is being locked goes on, and one that could not be is tried again.
        if (ProfileSession *session = m_sessions.sessionForLock(profile))
            session->lock(reason);
    }
}

// Not at once: a window that is about to open it may hear of it only now.
void ProfileHolders::lockUnheldLater()
{
    if (std::exchange(m_willLook, true))
        return;
    QMetaObject::invokeMethod(
            this,
            [this] {
                m_willLook = false;
                const auto profiles = unheld();
                for (const QUuid &profile : profiles) {
                    ProfileSession *session = m_sessions.sessionForLock(profile);
                    // Trying again after a failure is up to the kid.
                    if (session && session->state() != State::Locking)
                        session->lock(ProfileSession::LockReason::Closing);
                }
            },
            Qt::QueuedConnection);
}

void ProfileHolders::add(const Entry &entry)
{
    if (entry.kind != EntryKind::Profile)
        return;
    m_models[entry.id] = new SiteRecordsModel(m_records, entry.profile, this);
    if (m_editors.contains(entry.profile))
        return;
    auto *editor = new ProfileSettingsEditor(m_settings, entry.profile, this);
    m_editors[entry.profile] = editor;
    connect(entry.context, &BrowsingContext::readyChanged, editor, &ProfileSettingsEditor::reload);
    connect(editor, &ProfileSettingsEditor::changed, this, [this, editor, id = entry.profile] {
        if (editor->available())
            m_sessions.noteLockMinutes(id, editor->lockMinutes());
    });
}

void ProfileHolders::retire(const Entry &entry)
{
    if (const auto downloads = m_downloads.take(entry.id)) {
        downloads->disconnect(this);
        emit savingChanged();
    }
    if (SiteRecordsModel *model = m_models.take(entry.id)) {
        model->retire();
        model->deleteLater();
    }
    const auto left = m_entries.ofProfile(entry.profile);
    const bool isLast = std::none_of(left.begin(), left.end(), [this](const Entry &other) {
        return m_models.contains(other.id);
    });
    if (!isLast)
        return;
    if (ProfileSettingsEditor *editor = m_editors.take(entry.profile)) {
        editor->retire();
        editor->deleteLater();
    }
}

void ProfileHolders::watchDownloads(qint64 entry, DownloadList *downloads)
{
    if (!downloads || !m_entries.entry(entry))
        return;
    m_downloads[entry] = downloads;
    connect(downloads, &DownloadList::savingChanged, this, &ProfileHolders::savingChanged);
}

QStringList ProfileHolders::savingIn(const QString &profile) const
{
    QStringList names;
    const auto entries = m_entries.ofProfile(idFromText(profile).value_or(QUuid()));
    for (const Entry &entry : entries) {
        if (const auto downloads = m_downloads.value(entry.id))
            names += downloads->savingNames();
    }
    return names;
}

ProfileSettingsEditor *ProfileHolders::settingsOf(const QString &profile) const
{
    return m_editors.value(idFromText(profile).value_or(QUuid()));
}

SiteRecordsModel *ProfileHolders::recordsOf(qint64 entry) const
{
    return m_models.value(entry);
}

} // namespace wakaba
