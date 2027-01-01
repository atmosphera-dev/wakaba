// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profilesessions.h"

#include <QPointer>

#include <algorithm>
#include <utility>

namespace wakaba {

using State = ProfileSession::State;

ProfileSessions::ProfileSessions(ProfileRegistry &registry, ProfileBackend &backend,
                                 QObject *parent)
    : QObject(parent), m_registry(registry), m_backend(backend)
{
    connect(&m_registry, &ProfileRegistry::changed, this, &ProfileSessions::sync);
    sync();
}

ProfileSession *ProfileSessions::session(const QUuid &id) const
{
    return m_registry.profile(id) ? m_sessions.value(id) : nullptr;
}

QList<QUuid> ProfileSessions::profilesToLock() const
{
    QList<QUuid> ids;
    for (const Profile &profile : m_registry.profiles()) {
        const auto *found = m_sessions.value(profile.id);
        if (found && found->state() != State::Locked)
            ids.append(profile.id);
    }
    for (auto it = m_sessions.cbegin(); it != m_sessions.cend(); ++it) {
        if (it.value()->state() != State::Locked && !ids.contains(it.key()))
            ids.append(it.key());
    }
    return ids;
}

ProfileSession *ProfileSessions::sessionForLock(const QUuid &id) const
{
    return m_sessions.value(id);
}

ProfileSessions::CreateResult ProfileSessions::create(const QString &handle,
                                                      const std::optional<ProfilePicture> &picture,
                                                      Password password, const QString &colorId)
{
    if (m_new)
        return CreateResult::Busy;
    if (password.isEmpty())
        return CreateResult::NoPassword;
    switch (m_registry.checkHandle(handle)) {
    case HandleProblem::None:
        break;
    case HandleProblem::Taken:
        return CreateResult::HandleTaken;
    default:
        return CreateResult::InvalidHandle;
    }
    const std::optional<QUuid> id = m_registry.prepareNew();
    if (!id)
        return CreateResult::Failed;

    m_new = NewProfile{*id, handle, picture, colorId, makeSession(*id)};
    m_new->session->create(std::move(password),
                           [this, id = *id](bool ok) { finishCreating(id, ok); });
    return CreateResult::Created;
}

ProfileSessions::RemoveResult ProfileSessions::remove(const QUuid &id, const QString &handle)
{
    const auto listed = m_registry.profile(id);
    ProfileSession *found = session(id);
    if (!listed || !found || (!listed->halfDeleted && listed->handle != handle))
        return RemoveResult::UnknownProfile;
    if (m_removing.contains(id))
        return RemoveResult::Removed;
    if (found->isChangingPassword())
        return RemoveResult::Busy;
    m_removing.insert(id, {handle, listed->halfDeleted});
    emit removeStarted(id);
    // Not if it is being locked already. Whoever shows it lets go of it, as with every lock.
    found->lock(ProfileSession::LockReason::Kid);
    if (found->state() == State::Locked)
        goOnRemoving(id);
    return RemoveResult::Removed;
}

bool ProfileSessions::isHalfDeleted(const QUuid &id) const
{
    const auto listed = m_registry.profile(id);
    const auto removal = m_removing.constFind(id);
    return listed && listed->halfDeleted && (removal == m_removing.cend() || removal->isRetry);
}

void ProfileSessions::goOnRemoving()
{
    const auto profiles = m_registry.profiles();
    for (const Profile &profile : profiles) {
        if (profile.halfDeleted)
            remove(profile.id, profile.handle);
    }
}

void ProfileSessions::goOnRemoving(const QUuid &id)
{
    const auto found = m_removing.find(id);
    const ProfileSession *locked = m_sessions.value(id);
    if (found == m_removing.end() || !found->handle || !locked)
        return;
    if (locked->lockProgress() == ProfileSession::LockProgress::Failed) {
        finishRemoving(id, RemoveResult::NotLocked);
        return;
    }
    if (locked->state() != State::Locked)
        return;
    const QString handle = *std::exchange(found->handle, std::nullopt);
    switch (m_registry.beginRemoving(id, handle)) {
    case RegistryResult::Done:
        break;
    case RegistryResult::UnknownProfile:
    case RegistryResult::HandleChanged:
        finishRemoving(id, RemoveResult::UnknownProfile);
        return;
    default:
        finishRemoving(id, RemoveResult::NotStarted);
        return;
    }
    m_backend.remove(m_registry.folderOf(id), [self = QPointer(this), id](bool ok) {
        if (!self)
            return;
        const bool isGone = ok && self->m_registry.finishRemoving(id) == RegistryResult::Done;
        self->finishRemoving(id, isGone ? RemoveResult::Removed : RemoveResult::FilesLeft);
    });
}

void ProfileSessions::finishRemoving(const QUuid &id, RemoveResult result)
{
    m_removing.remove(id);
    emit removeFinished(result, id);
}

bool ProfileSessions::changePassword(const QUuid &id, Password current, Password next,
                                     std::function<void(PasswordChange)> changed)
{
    ProfileSession *found = session(id);
    if (!found || !canChangePassword() || m_removing.contains(id))
        return false;
    return found->changePassword(
            std::move(current), std::move(next),
            [self = QPointer(this), id, changed = std::move(changed)](PasswordChange result) {
                // Before anybody is told that it has ended.
                const ProfileSession *now = self ? self->m_sessions.value(id) : nullptr;
                if (now && (now->state() != State::Unlocked || result == PasswordChange::Unknown))
                    self->m_passwordChanges[id] = result;
                // Now it is known which password opens the profile. A wrong one doesn't say that.
                else if (now && result != PasswordChange::WrongPassword)
                    self->m_passwordChanges.remove(id);
                if (changed)
                    changed(result);
            });
}

std::optional<PasswordChange> ProfileSessions::passwordChange(const QUuid &id) const
{
    const auto found = m_passwordChanges.constFind(id);
    return found == m_passwordChanges.cend() ? std::nullopt : std::optional(*found);
}

bool ProfileSessions::isChangingPassword(const QUuid &id) const
{
    const ProfileSession *found = m_sessions.value(id);
    return found && found->isChangingPassword();
}

void ProfileSessions::lockAll(ProfileSession::LockReason reason)
{
    // Locking can change the list of sessions.
    const QList<ProfileSession *> sessions = m_sessions.values();
    for (ProfileSession *session : sessions)
        session->lock(reason);
}

void ProfileSessions::backendLocked(const QUuid &id, ProfileSession::LockReason reason)
{
    // Not session(): a profile that is still being created can be locked, too.
    if (ProfileSession *session = m_sessions.value(id))
        session->lock(reason);
}

bool ProfileSessions::allLocked() const
{
    return std::all_of(m_sessions.begin(), m_sessions.end(), [](const ProfileSession *session) {
        return session->state() == State::Locked;
    });
}

ProfileSession *ProfileSessions::makeSession(const QUuid &id)
{
    auto *session = new ProfileSession(m_registry.folderOf(id), m_backend, this);
    m_sessions.insert(id, session);
    connect(session, &ProfileSession::stateChanged, this, [this, id] { onSessionChanged(id); });
    connect(session, &ProfileSession::lockProgressChanged, this, [this, id] {
        emit sessionChanged(id);
        goOnRemoving(id);
    });
    connect(session, &ProfileSession::changingPasswordChanged, this,
            [this, id] { emit changingPasswordChanged(id); });
    connect(session, &ProfileSession::unlockRefused, this, [this, id] { emit unlockRefused(id); });
    return session;
}

void ProfileSessions::sync()
{
    for (const Profile &profile : m_registry.profiles()) {
        if (!m_sessions.contains(profile.id))
            makeSession(profile.id);
    }
    dropUnlisted();
    emit profilesChanged();
}

void ProfileSessions::dropUnlisted()
{
    m_sessions.removeIf([this](const auto &item) {
        const bool isNew = m_new && m_new->id == item.key();
        if (isNew || item.value()->state() != State::Locked || m_registry.profile(item.key()))
            return false;
        m_changesLost.remove(item.key());
        m_passwordChanges.remove(item.key());
        m_lockMinutes.remove(item.key());
        // It can be the one that is telling us something right now.
        item.value()->deleteLater();
        return true;
    });
}

void ProfileSessions::finishCreating(const QUuid &id, bool ok)
{
    if (!m_new || m_new->id != id)
        return;
    const NewProfile created = *std::exchange(m_new, std::nullopt);
    CreateResult result = CreateResult::Failed;
    if (ok) {
        switch (m_registry.add(created.id, created.handle, created.picture, created.colorId)) {
        case RegistryResult::Done:
            result = CreateResult::Created;
            break;
        case RegistryResult::NoFolder:
            break;
        default:
            result = CreateResult::NotListed;
            break;
        }
        if (result != CreateResult::Created)
            created.session->lock(ProfileSession::LockReason::Closing);
    }
    dropUnlisted();
    emit createFinished(result, result == CreateResult::Created ? created.id : QUuid());
}

void ProfileSessions::noteChangesLost(const QUuid &id)
{
    m_changesLost.insert(id);
    emit changesLostChanged(id);
}

void ProfileSessions::onSessionChanged(const QUuid &id)
{
    const auto *changed = m_sessions.value(id);
    if (changed && changed->state() == State::Unlocked) {
        m_changesLost.remove(id);
        m_passwordChanges.remove(id);
    }
    emit sessionChanged(id);
    dropUnlisted();
    goOnRemoving(id);
}

} // namespace wakaba
