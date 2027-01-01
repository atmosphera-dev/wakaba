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

namespace {

ProfilesController::PasswordResult resultOf(PasswordChange change)
{
    switch (change) {
    case PasswordChange::Done:
        return ProfilesController::PasswordDone;
    case PasswordChange::WrongPassword:
        return ProfilesController::PasswordWrong;
    case PasswordChange::Failed:
        return ProfilesController::PasswordFailed;
    case PasswordChange::Unknown:
        break;
    }
    return ProfilesController::PasswordUnknown;
}

} // namespace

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
    connect(&m_sessions, &ProfileSessions::removeStarted, this, [this](const QUuid &id) {
        if (id == m_selected)
            setManagementProblem({});
    });
    connect(&m_sessions, &ProfileSessions::removeFinished, this,
            &ProfilesController::onRemoveFinished);
    connect(&m_sessions, &ProfileSessions::changingPasswordChanged, this, [this](const QUuid &id) {
        if (id == m_selected)
            emit passwordChangeChanged();
    });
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

QString ProfilesController::colorId() const
{
    const auto selected = profile();
    return selected ? selected->colorId : QString();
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

QString ProfilesController::profileId() const
{
    return m_selected.isNull() ? QString() : idToText(m_selected);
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

void ProfilesController::chooseColor(const QString &id)
{
    if (m_createAttempt == CreateWorking)
        return;
    m_newColorId = id;
    emit newProfileChanged();
}

bool ProfilesController::setColor(const QString &id)
{
    return !isLocked() && m_sessions.registry().setColor(m_selected, id) == RegistryResult::Done;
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
    if (!found || !password || isRemoving() || isHalfDeleted())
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

int ProfilesController::newHandleProblem(const QString &handle) const
{
    return int(m_sessions.registry().checkHandle(handle, m_selected));
}

bool ProfilesController::isSelected(const QString &id, const QString &handle) const
{
    const std::optional<Profile> found = profile();
    return found && idToText(found->id) == id && found->handle == handle;
}

void ProfilesController::setManagementProblem(const QString &problem)
{
    m_managementProblem = problem;
    emit managementChanged();
}

QString ProfilesController::busyWithPassword()
{
    return tr("The password of this profile is being changed. Try again in a moment.");
}

void ProfilesController::setPasswordResult(const QUuid &id, PasswordResult result)
{
    if (result == PasswordNone)
        m_passwordResults.remove(id);
    else
        m_passwordResults[id] = result;
    if (id == m_selected)
        emit passwordChangeChanged();
}

int ProfilesController::lockedPasswordResult() const
{
    const std::optional<PasswordChange> change = m_sessions.passwordChange(m_selected);
    return change && isLocked() ? resultOf(*change) : PasswordNone;
}

void ProfilesController::forgetPasswordResult()
{
    setPasswordResult(m_selected, PasswordNone);
}

void ProfilesController::changePassword(const QString &id, PasswordHandover *current,
                                        PasswordHandover *next)
{
    Password from = current ? current->take() : Password();
    Password to = next ? next->take() : Password();
    // While another change is under way, nobody can say that the old password still works.
    if (m_selected.isNull() || id != profileId() || isChangingPassword())
        return;
    setPasswordResult(m_selected, PasswordNone);
    const bool isStarted = m_sessions.changePassword(
            m_selected, std::move(from), std::move(to),
            [self = QPointer(this), id = m_selected](PasswordChange result) {
                if (self)
                    self->setPasswordResult(id, resultOf(result));
            });
    if (!isStarted)
        setPasswordResult(m_selected, PasswordFailed);
}

void ProfilesController::forgetManagementProblem()
{
    setManagementProblem({});
}

bool ProfilesController::rename(const QString &id, const QString &handle, const QString &newHandle)
{
    if (isLocked())
        return false;
    if (!isSelected(id, handle)) {
        setManagementProblem(tr("This profile was changed in another window. Nothing is changed "
                                "here."));
        return false;
    }
    if (isChangingPassword()) {
        setManagementProblem(busyWithPassword());
        return false;
    }
    const RegistryResult result = m_sessions.registry().setHandle(m_selected, newHandle);
    const bool isDone = result == RegistryResult::Done;
    setManagementProblem(isDone ? QString()
                                 : result == RegistryResult::HandleTaken
                                 ? tr("Another profile has this handle.")
                                 : tr("Wakaba couldn't save this handle. The old one stays."));
    return isDone;
}

void ProfilesController::remove(const QString &id, const QString &handle)
{
    if ((id != profileId() || !isHalfDeleted()) && !isSelected(id, handle)) {
        onRemoveFinished(ProfileSessions::RemoveResult::UnknownProfile, m_selected);
        return;
    }
    const auto started = m_sessions.remove(m_selected, handle);
    if (started != ProfileSessions::RemoveResult::Removed)
        onRemoveFinished(started, m_selected);
    else
        emit managementChanged();
}

void ProfilesController::onRemoveFinished(ProfileSessions::RemoveResult result, const QUuid &id)
{
    if (id != m_selected || id.isNull())
        return;
    switch (result) {
    case ProfileSessions::RemoveResult::Removed:
    // See halfDeleted.
    case ProfileSessions::RemoveResult::FilesLeft:
        setManagementProblem({});
        return;
    case ProfileSessions::RemoveResult::NotLocked:
        setManagementProblem(tr("Wakaba could not lock this profile. Nothing is deleted. You can "
                                "try again."));
        return;
    case ProfileSessions::RemoveResult::Busy:
        setManagementProblem(busyWithPassword());
        return;
    case ProfileSessions::RemoveResult::UnknownProfile:
        setManagementProblem(tr("This profile was changed in another window. Nothing is deleted."));
        return;
    case ProfileSessions::RemoveResult::NotStarted:
        setManagementProblem(tr("Wakaba couldn't begin to delete this profile. Nothing is deleted. "
                                "You can try again."));
        return;
    }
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
    auto request = std::make_shared<PendingCreate>(PendingCreate{
            handle, m_newPicture, m_newColorId, password->take(), ++m_createGeneration});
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
    const auto started = m_sessions.create(request->handle, request->picture,
                                           std::move(request->password), request->colorId);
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
    m_newColorId.clear();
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
    m_passwordResults.remove(m_selected);
    m_selected = id;
    setManagementProblem({});
    emit passwordChangeChanged();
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
    emit managementChanged();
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
        m_passwordResults.remove(id);
        const ProfileSettings now = m_settings.settings(id).value_or(ProfileSettings());
        m_sessions.noteLockMinutes(id, toMinutes(now.autoLock.time));
    }
    if (id != m_selected)
        return;
    emit selectedChanged();
    emit settingsChanged();
    emit passwordChangeChanged();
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
