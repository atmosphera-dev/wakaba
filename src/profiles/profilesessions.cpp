// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profilesessions.h"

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
                                                      Password password)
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

    m_new = NewProfile{*id, handle, picture, makeSession(*id)};
    m_new->session->create(std::move(password),
                           [this, id = *id](bool ok) { finishCreating(id, ok); });
    return CreateResult::Created;
}

ProfileSessions::RemoveResult ProfileSessions::remove(const QUuid &id)
{
    const ProfileSession *found = session(id);
    if (!found)
        return RemoveResult::UnknownProfile;
    if (found->state() != State::Locked)
        return RemoveResult::NotLocked;
    switch (m_registry.remove(id)) {
    case RegistryResult::Done:
        return RemoveResult::Removed;
    case RegistryResult::FilesLeft:
        return RemoveResult::FilesLeft;
    case RegistryResult::UnknownProfile:
        return RemoveResult::UnknownProfile;
    case RegistryResult::FileNotUsable:
        return RemoveResult::FileNotUsable;
    default:
        return RemoveResult::WriteFailed;
    }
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
    connect(session, &ProfileSession::lockProgressChanged, this,
            [this, id] { emit sessionChanged(id); });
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
        switch (m_registry.add(created.id, created.handle, created.picture)) {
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
    if (const auto *changed = m_sessions.value(id); changed && changed->state() == State::Unlocked)
        m_changesLost.remove(id);
    emit sessionChanged(id);
    dropUnlisted();
}

} // namespace wakaba
