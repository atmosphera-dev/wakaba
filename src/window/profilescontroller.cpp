// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profilescontroller.h"

#include "idtext.h"
#include "profileicons.h"
#include "roundedpicture.h"

#include <QPointer>

#include <algorithm>
#include <utility>

namespace wakaba {

using State = ProfileSession::State;
using LockReason = ProfileSession::LockReason;

ProfilesController::ProfilesController(ProfileSessions &sessions, ProfileSettingsStore &settings,
                                       QObject *parent)
    : QObject(parent), m_sessions(sessions), m_settings(settings), m_model(sessions)
{
    m_createDispatch = [this](std::function<void()> work) {
        QMetaObject::invokeMethod(this, std::move(work), Qt::QueuedConnection);
    };
    connect(&m_sessions, &ProfileSessions::profilesChanged, this,
            &ProfilesController::onProfilesChanged);
    connect(&m_sessions, &ProfileSessions::sessionChanged, this,
            &ProfilesController::onSessionChanged);
    connect(&m_sessions, &ProfileSessions::unlockRefused, this,
            &ProfilesController::onUnlockRefused);
    connect(&m_sessions, &ProfileSessions::changesLostChanged, this, [this](const QUuid &id) {
        if (id == m_selected)
            emit selectedChanged();
    });
    connect(&m_sessions, &ProfileSessions::createFinished, this,
            &ProfilesController::onCreateFinished);
    onProfilesChanged();
}

ProfilesController::~ProfilesController()
{
    // A scheduler can outlive this consumer. Its captured request must not keep
    // the password after the controller has gone.
    if (m_pendingCreate)
        m_pendingCreate->password.wipe();
}

QString ProfilesController::handle() const
{
    const std::optional<Profile> found = profile();
    return found ? found->handle : QString();
}

QUrl ProfilesController::picture() const
{
    const std::optional<Profile> found = profile();
    return found && !found->picture.isEmpty() ? QUrl::fromLocalFile(found->picture)
                                              : ProfileListModel::defaultPicture();
}

bool ProfilesController::isLocked() const
{
    const ProfileSession *found = session();
    return !found || found->state() != State::Unlocked;
}

QString ProfilesController::iconId() const
{
    const auto selected = profile();
    return selected ? selected->iconId : QString();
}

int ProfilesController::lockProgress() const
{
    const ProfileSession *found = session();
    return int(found ? found->lockProgress() : ProfileSession::LockProgress::Done);
}

int ProfilesController::lockReason() const
{
    const ProfileSession *found = session();
    return int(found ? found->lockReason() : LockReason::None);
}

int ProfilesController::idleMinutes() const
{
    return lockReason() == int(LockReason::Idle) ? m_sessions.lockMinutes(m_selected) : 0;
}

int ProfilesController::unlockAttempt() const
{
    const ProfileSession *found = session();
    if (found && found->state() == State::Unlocking)
        return UnlockChecking;
    return m_refused.contains(m_selected) ? UnlockRefused : UnlockIdle;
}

QList<int> ProfilesController::lockChoices() const
{
    QList<int> choices;
    for (const AutoLockTime time : autoLockTimes())
        choices << toMinutes(time);
    return choices;
}

QUrl ProfilesController::newPicture() const
{
    return m_newPicture && m_newPicture->iconId().isEmpty() ? pictureAddress(m_newPicture->png())
                                                            : ProfileListModel::defaultPicture();
}

QString ProfilesController::newIconId() const
{
    if (m_newPicture)
        return m_newPicture->iconId();
    QSet<QString> used;
    const auto profiles = m_sessions.registry().profiles();
    for (const auto &profile : profiles)
        used.insert(profile.iconId);
    const ProfileIcons icons;
    const QSet<QString> all = used + m_otherIcons;
    const QString next = icons.nextIcon(all);
    return all.contains(next) ? icons.nextIcon(used) : next;
}

void ProfilesController::setOtherIcons(const QSet<QString> &icons)
{
    if (m_otherIcons == icons)
        return;
    m_otherIcons = icons;
    emit newProfileChanged();
}

void ProfilesController::chooseIcon(const QString &id)
{
    if (m_createAttempt == CreateWorking || ProfileIcons().picture(id, 64).isEmpty())
        return;
    m_newPicture = ProfilePicture::icon(id);
    m_newPictureProblem = PictureProblem::None;
    emit newProfileChanged();
}

bool ProfilesController::setIcon(const QString &id)
{
    if (isLocked() || ProfileIcons().picture(id, 64).isEmpty())
        return false;
    return m_sessions.registry().setPicture(m_selected, ProfilePicture::icon(id))
            == RegistryResult::Done;
}

bool ProfilesController::replacePicture(const QUrl &file)
{
    if (isLocked() || !file.isLocalFile())
        return false;
    const auto picture = ProfilePicture::fromFile(file.toLocalFile());
    return picture && m_sessions.registry().setPicture(m_selected, picture) == RegistryResult::Done;
}

QUuid ProfilesController::idOf(const QString &handle) const
{
    const QList<Profile> profiles = m_sessions.registry().profiles();
    const auto found = std::find_if(profiles.begin(), profiles.end(), [&](const Profile &profile) {
        return profile.handle == handle;
    });
    return found == profiles.end() ? QUuid() : found->id;
}

bool ProfilesController::isHandleOf(const QString &handle, const QString &id) const
{
    const QUuid found = idOf(handle);
    return !found.isNull() && found == idFromText(id);
}

void ProfilesController::unlock(PasswordHandover *password)
{
    ProfileSession *found = m_sessions.session(m_selected);
    if (!found || !password)
        return;
    m_refused.remove(m_selected);
    if (found->unlock(password->take())) {
        m_unlocking.insert(m_selected);
        emit unlockStarted(m_selected);
    }
}

void ProfilesController::lock()
{
    if (ProfileSession *found = m_sessions.session(m_selected))
        found->lock(LockReason::Kid);
}

void ProfilesController::setLockMinutes(int minutes)
{
    const std::optional<AutoLockTime> time = autoLockTimeFromMinutes(minutes);
    if (!time)
        return;
    ProfileSettings changed = settings();
    changed.autoLock.time = *time;
    changeSettings(changed);
}

void ProfilesController::setLockWithComputer(bool on)
{
    ProfileSettings changed = settings();
    changed.autoLock.withComputer = on;
    changeSettings(changed);
}

void ProfilesController::setPopupNotice(bool on)
{
    ProfileSettings changed = settings();
    changed.popupNotice = on;
    changeSettings(changed);
}

int ProfilesController::handleProblem(const QString &handle) const
{
    return int(m_sessions.registry().checkHandle(handle));
}

void ProfilesController::choosePicture(const QUrl &file)
{
    m_newPictureProblem = PictureProblem::Unreadable;
    if (file.isLocalFile()) {
        if (auto picture = ProfilePicture::fromFile(file.toLocalFile(), &m_newPictureProblem)) {
            m_newPicture = std::move(picture);
            m_newPictureProblem = PictureProblem::None;
        }
    }
    emit newProfileChanged();
}

void ProfilesController::create(const QString &handle, PasswordHandover *password)
{
    if (m_createAttempt == CreateWorking || !password)
        return;
    auto request = std::make_shared<PendingCreate>(
            PendingCreate{handle, m_newPicture, password->take(), ++m_createGeneration});
    m_pendingCreate = request;
    m_createAttempt = CreateWorking;
    emit newProfileChanged();
    m_createDispatch([self = QPointer(this), request] {
        if (self)
            self->startCreating(request);
        else
            request->password.wipe();
    });
}

void ProfilesController::setCreateDispatch(CreateDispatch dispatch)
{
    if (dispatch)
        m_createDispatch = std::move(dispatch);
}

void ProfilesController::cancelPendingCreate()
{
    if (!m_pendingCreate)
        return;
    m_pendingCreate->password.wipe();
    m_pendingCreate.reset();
    ++m_createGeneration;
    m_createAttempt = CreateIdle;
    emit newProfileChanged();
}

void ProfilesController::startCreating(const std::shared_ptr<PendingCreate> &request)
{
    if (request->generation != m_createGeneration || m_pendingCreate != request) {
        request->password.wipe();
        return;
    }
    m_pendingCreate.reset();
    m_createsHere = true;
    emit createStarted();
    if (!request->picture)
        request->picture = ProfilePicture::icon(newIconId());
    const auto started =
            m_sessions.create(request->handle, request->picture, std::move(request->password));
    if (started != ProfileSessions::CreateResult::Created) {
        m_createsHere = false;
        m_createAttempt = CreateFailed;
        emit newProfileChanged();
    }
}

void ProfilesController::forgetNewProfile()
{
    if (m_createAttempt == CreateWorking)
        return;
    m_newPicture.reset();
    m_newPictureProblem = PictureProblem::None;
    m_createAttempt = CreateIdle;
    emit newProfileChanged();
}

ProfileSettings ProfilesController::settings() const
{
    return isLocked() ? ProfileSettings()
                      : m_settings.settings(m_selected).value_or(ProfileSettings());
}

void ProfilesController::changeSettings(const ProfileSettings &settings)
{
    if (isLocked())
        return;
    m_settings.setSettings(m_selected, settings);
    m_sessions.noteLockMinutes(m_selected, lockMinutes());
    // Also when it failed, so that the screen shows what is true.
    emit settingsChanged();
}

void ProfilesController::selectId(const QUuid &id)
{
    if (m_selected == id)
        return;
    m_refused.remove(m_selected);
    m_selected = id;
    emit selectedChanged();
    emit settingsChanged();
}

void ProfilesController::onProfilesChanged()
{
    if (!profile())
        selectId({});
    emit profilesChanged();
    if (!m_newPicture)
        emit newProfileChanged();
    emit lockAvailabilityChanged();
    // The handle or the picture can be another one.
    emit selectedChanged();
}

void ProfilesController::onSessionChanged(const QUuid &id)
{
    emit lockAvailabilityChanged();
    const ProfileSession *changed = m_sessions.session(id);
    // Locked before it was open: nobody hears how that try would have ended.
    if (changed && changed->state() == State::Locking)
        m_unlocking.remove(id);
    if (changed && changed->state() == State::Unlocked) {
        m_unlocking.remove(id);
        const ProfileSettings now = m_settings.settings(id).value_or(ProfileSettings());
        m_sessions.noteLockMinutes(id, toMinutes(now.autoLock.time));
    }
    if (id != m_selected)
        return;
    emit selectedChanged();
    emit settingsChanged();
}

void ProfilesController::onUnlockRefused(const QUuid &id)
{
    if (!m_unlocking.remove(id))
        return;
    m_refused.insert(id);
    if (id == m_selected)
        emit selectedChanged();
}

void ProfilesController::onCreateFinished(ProfileSessions::CreateResult result, const QUuid &id)
{
    if (!std::exchange(m_createsHere, false))
        return;
    if (result != ProfileSessions::CreateResult::Created) {
        m_createAttempt = CreateFailed;
        emit newProfileChanged();
        return;
    }
    m_createAttempt = CreateIdle;
    forgetNewProfile();
    onSessionChanged(id);
    emit created(id);
}

} // namespace wakaba
