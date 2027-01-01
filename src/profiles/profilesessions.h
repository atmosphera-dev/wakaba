// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "profileregistry.h"
#include "profilesession.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QUuid>

#include <functional>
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
        // It could not be locked. Nothing is deleted.
        NotLocked,
        // Its password is being changed. Nothing is deleted.
        Busy,
        // There is no such profile, or it has another handle by now. Nothing is deleted.
        UnknownProfile,
        // The list could not be written. Nothing is deleted.
        NotStarted,
        // Some of it is still there. It can't be used any more, but this can be tried again.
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
                        Password password, const QString &colorId = {});
    // Locks a profile, if it still has this handle or is half deleted, and deletes it with
    // everything in it.
    // Nobody is asked about its pages. Returns Removed when it was started; removeFinished()
    // then says how it ended.
    RemoveResult remove(const QUuid &id, const QString &handle);
    // Goes on with what an earlier Wakaba did not finish.
    void goOnRemoving();
    bool isRemoving(const QUuid &id) const { return m_removing.contains(id); }
    // Whether it can only be deleted any more, because an earlier try left some of it. Not while
    // the first one is still at work.
    bool isHalfDeleted(const QUuid &id) const;

    bool canChangePassword() const { return m_backend.canChangePassword(); }
    // See ProfileSession. Also false when the engine can't do it, or the profile is being removed.
    bool changePassword(const QUuid &id, Password current, Password next,
                        std::function<void(PasswordChange)> changed);
    // Also in another window.
    bool isChangingPassword(const QUuid &id) const;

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
    // The same about a change of its password that ended when it was locked, or of which nobody
    // knows how it ended.
    std::optional<PasswordChange> passwordChange(const QUuid &id) const;
    // Kept from the time when it was unlocked: after how many minutes without use it locks.
    void noteLockMinutes(const QUuid &id, int minutes) { m_lockMinutes[id] = minutes; }
    int lockMinutes(const QUuid &id) const { return m_lockMinutes.value(id); }

signals:
    // The profiles in the list, or what is known about them, changed.
    void profilesChanged();
    void sessionChanged(const QUuid &id);
    void changingPasswordChanged(const QUuid &id);
    void unlockRefused(const QUuid &id);
    void changesLostChanged(const QUuid &id);
    // id is null when there is no new profile in the list.
    void createFinished(wakaba::ProfileSessions::CreateResult result, const QUuid &id);
    void removeStarted(const QUuid &id);
    void removeFinished(wakaba::ProfileSessions::RemoveResult result, const QUuid &id);

private:
    struct NewProfile
    {
        QUuid id;
        QString handle;
        std::optional<ProfilePicture> picture;
        QString colorId;
        ProfileSession *session = nullptr;
    };

    ProfileSession *makeSession(const QUuid &id);
    // Gives every listed profile a session.
    void sync();
    // An unlisted profile keeps its session until it is locked.
    void dropUnlisted();
    void finishCreating(const QUuid &id, bool ok);
    void onSessionChanged(const QUuid &id);
    // To be called when the lock of a profile that is being removed may have ended.
    void goOnRemoving(const QUuid &id);
    void finishRemoving(const QUuid &id, RemoveResult result);

    ProfileRegistry &m_registry;
    ProfileBackend &m_backend;
    QHash<QUuid, ProfileSession *> m_sessions;
    std::optional<NewProfile> m_new;
    struct Removal
    {
        // That was asked about. None any more when its files are being deleted.
        std::optional<QString> handle;
        // An earlier one has failed.
        bool isRetry = false;
    };
    QHash<QUuid, Removal> m_removing;
    QSet<QUuid> m_changesLost;
    QHash<QUuid, PasswordChange> m_passwordChanges;
    QHash<QUuid, int> m_lockMinutes;
};

} // namespace wakaba
