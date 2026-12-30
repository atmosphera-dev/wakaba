// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "profileregistry.h"
#include "profilesession.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QUuid>

#include <optional>

namespace wakaba {

// A session for every profile in the list, all of them locked at first. Creates and
// removes profiles, so that the list, the folders and the sessions stay together.
class ProfileSessions : public QObject
{
    Q_OBJECT

public:
    enum class CreateResult {
        Created,
        // Another profile is being created.
        Busy,
        NoPassword,
        InvalidHandle,
        HandleTaken,
        // There is no profile: the backend refused, or there is no place for it.
        Failed,
        // The profile exists but could not be put in the list. It is locked again,
        // and its folder is one of the leftovers at the next start.
        NotListed,
    };
    Q_ENUM(CreateResult)

    enum class RemoveResult {
        Removed,
        NotLocked,
        UnknownProfile,
        FileNotUsable,
        WriteFailed,
        // It is not in the list any more, but some of its files are still there.
        FilesLeft,
    };
    Q_ENUM(RemoveResult)

    // The registry and the backend must outlive this object.
    ProfileSessions(ProfileRegistry &registry, ProfileBackend &backend, QObject *parent = nullptr);

    ProfileRegistry &registry() const { return m_registry; }
    // Returns null for a profile that is not in the list.
    ProfileSession *session(const QUuid &id) const;
    // Lock transactions also include a creation not yet in the registry and
    // an unlisted profile whose lock has not finished.
    QList<QUuid> profilesToLock() const;
    ProfileSession *sessionForLock(const QUuid &id) const;

    // Starts creating a profile, which is unlocked afterwards. Returns Created when
    // it was started; createFinished() then says how it ended.
    CreateResult create(const QString &handle, const std::optional<ProfilePicture> &picture,
                        Password password);
    // Deletes a locked profile with everything in it.
    RemoveResult remove(const QUuid &id);

    void lockAll(ProfileSession::LockReason reason);
    // To be called when the backend locked a profile by itself, or finished locking one
    // after it had said that it failed. The reason of a lock that was asked for stays.
    void backendLocked(const QUuid &id, ProfileSession::LockReason reason);
    // Includes a profile that is being created.
    bool allLocked() const;

    // What the lock page of a profile says, in whatever window. Kept until it is unlocked
    // again: its last changes could not be written.
    void noteChangesLost(const QUuid &id);
    bool changesLost(const QUuid &id) const { return m_changesLost.contains(id); }
    // Kept from the time when it was unlocked: after how many minutes without use it locks.
    void noteLockMinutes(const QUuid &id, int minutes) { m_lockMinutes[id] = minutes; }
    int lockMinutes(const QUuid &id) const { return m_lockMinutes.value(id); }

signals:
    // The profiles in the list, or what is known about them, changed.
    void profilesChanged();
    void sessionChanged(const QUuid &id);
    void unlockRefused(const QUuid &id);
    void changesLostChanged(const QUuid &id);
    // id is null when there is no new profile in the list.
    void createFinished(wakaba::ProfileSessions::CreateResult result, const QUuid &id);

private:
    struct NewProfile
    {
        QUuid id;
        QString handle;
        std::optional<ProfilePicture> picture;
        ProfileSession *session = nullptr;
    };

    ProfileSession *makeSession(const QUuid &id);
    // Gives every listed profile a session.
    void sync();
    // An unlisted profile keeps its session until it is locked.
    void dropUnlisted();
    void finishCreating(const QUuid &id, bool ok);
    void onSessionChanged(const QUuid &id);

    ProfileRegistry &m_registry;
    ProfileBackend &m_backend;
    QHash<QUuid, ProfileSession *> m_sessions;
    std::optional<NewProfile> m_new;
    QSet<QUuid> m_changesLost;
    QHash<QUuid, int> m_lockMinutes;
};

} // namespace wakaba
