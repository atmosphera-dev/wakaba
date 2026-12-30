// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "passwordhandover.h"
#include "profilelistmodel.h"
#include "profilepicture.h"
#include "profilesessions.h"
#include "profilesettings.h"

#include <QAbstractItemModel>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QUrl>
#include <QUuid>
#include <QtQmlIntegration/qqmlintegration.h>

#include <optional>
#include <functional>
#include <memory>

namespace wakaba {

// Everything a window needs to know and to do about the profiles: which one is
// selected, how unlocking and locking it goes, its settings, and the profile that is
// being made. The numbers it gives to the screens are in the order of their enums.
class ProfilesController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("It is made together with the profiles it is about.")
    Q_PROPERTY(QAbstractItemModel *profiles READ profiles CONSTANT)
    Q_PROPERTY(bool hasProfiles READ hasProfiles NOTIFY profilesChanged)
    Q_PROPERTY(bool canLockAll READ canLockAll NOTIFY lockAvailabilityChanged)

    // The selected profile.
    Q_PROPERTY(QString handle READ handle NOTIFY selectedChanged)
    Q_PROPERTY(QUrl picture READ picture NOTIFY selectedChanged)
    Q_PROPERTY(QString iconId READ iconId NOTIFY selectedChanged)
    // Whether nothing of it can be shown. True for every state but Unlocked.
    Q_PROPERTY(bool locked READ isLocked NOTIFY selectedChanged)
    Q_PROPERTY(int lockProgress READ lockProgress NOTIFY selectedChanged)
    Q_PROPERTY(int lockReason READ lockReason NOTIFY selectedChanged)
    // After how many minutes without use it was locked, if that is the reason and it
    // is known.
    Q_PROPERTY(int idleMinutes READ idleMinutes NOTIFY selectedChanged)
    // See LockPage.Attempt.
    Q_PROPERTY(int unlockAttempt READ unlockAttempt NOTIFY selectedChanged)
    Q_PROPERTY(bool changesLost READ changesLost NOTIFY selectedChanged)

    // Its settings, or the defaults while it is locked. 0 minutes means never.
    Q_PROPERTY(QList<int> lockChoices READ lockChoices CONSTANT)
    Q_PROPERTY(int lockMinutes READ lockMinutes NOTIFY settingsChanged)
    Q_PROPERTY(bool lockWithComputer READ lockWithComputer NOTIFY settingsChanged)
    Q_PROPERTY(bool popupNotice READ popupNotice NOTIFY settingsChanged)

    // The profile that is being made; see CreateProfilePage.
    Q_PROPERTY(QUrl newPicture READ newPicture NOTIFY newProfileChanged)
    Q_PROPERTY(QString newIconId READ newIconId NOTIFY newProfileChanged)
    Q_PROPERTY(int newPictureProblem READ newPictureProblem NOTIFY newProfileChanged)
    Q_PROPERTY(int createAttempt READ createAttempt NOTIFY newProfileChanged)

public:
    // In the order of LockPage.Attempt.
    enum UnlockAttempt { UnlockIdle, UnlockChecking, UnlockRefused };
    Q_ENUM(UnlockAttempt)
    // In the order of CreateProfilePage.Attempt.
    enum CreateAttempt { CreateIdle, CreateWorking, CreateFailed };
    Q_ENUM(CreateAttempt)

    enum class Start {
        // As long as there is a profile, one is selected.
        FirstProfile,
        // None is selected until show() is called.
        NoProfile,
    };

    // Both must outlive this object.
    ProfilesController(ProfileSessions &sessions, ProfileSettingsStore &settings,
                       QObject *parent = nullptr, Start start = Start::FirstProfile);
    ~ProfilesController() override;

    using CreateDispatch = std::function<void(std::function<void()>)>;
    // The application supplies a frame boundary; non-visual consumers use the
    // default queued dispatch. The controller never knows its window.
    void setCreateDispatch(CreateDispatch dispatch);
    void cancelPendingCreate();
    using LockDispatch = std::function<void(const QUuid &id)>;
    void setLockDispatch(LockDispatch dispatch) { m_lockDispatch = std::move(dispatch); }

    QAbstractItemModel *profiles() { return &m_model; }
    bool hasProfiles() const { return m_model.rowCount() > 0; }
    bool canLockAll() const { return !m_sessions.allLocked(); }

    QUuid selected() const { return m_selected; }
    // Null for none: the window shows something else than a password profile.
    void show(const QUuid &id) { selectId(id); }
    QString handle() const;
    QUrl picture() const;
    QString iconId() const;
    bool isLocked() const;
    int lockProgress() const;
    int lockReason() const;
    int idleMinutes() const;
    int unlockAttempt() const;
    bool changesLost() const { return m_sessions.changesLost(m_selected); }
    // An exact-unlock editor accepted new settings outside this adapter.
    void refreshSettings(const QUuid &id);

    QList<int> lockChoices() const;
    int lockMinutes() const { return toMinutes(settings().autoLock.time); }
    bool lockWithComputer() const { return settings().autoLock.withComputer; }
    bool popupNotice() const { return settings().popupNotice; }

    QUrl newPicture() const;
    QString newIconId() const;
    int newPictureProblem() const { return int(m_newPictureProblem); }
    int createAttempt() const { return m_createAttempt; }

    Q_INVOKABLE void select(const QString &handle);
    Q_INVOKABLE void selectIdForClosing(const QString &id);
    Q_INVOKABLE void unlock(wakaba::PasswordHandover *password);
    Q_INVOKABLE void lock();
    Q_INVOKABLE void lockAll();

    Q_INVOKABLE void setLockMinutes(int minutes);
    Q_INVOKABLE void setLockWithComputer(bool on);
    Q_INVOKABLE void setPopupNotice(bool on);

    // Why a new profile can't have this handle; see CreateProfilePage.HandleProblem.
    Q_INVOKABLE int handleProblem(const QString &handle) const;
    // Takes the picture in a file. If it can't be used, the one there is stays.
    Q_INVOKABLE void choosePicture(const QUrl &file);
    Q_INVOKABLE void chooseIcon(const QString &id);
    Q_INVOKABLE bool setIcon(const QString &id);
    Q_INVOKABLE bool replacePicture(const QUrl &file);
    Q_INVOKABLE void create(const QString &handle, wakaba::PasswordHandover *password);
    // The kid starts over with a new profile, or doesn't want one.
    Q_INVOKABLE void forgetNewProfile();

signals:
    void profilesChanged();
    void lockAvailabilityChanged();
    void selectedChanged();
    void settingsChanged();
    void newProfileChanged();
    // From here, not from another window.
    void unlockStarted(const QUuid &id);
    void createStarted();
    // There is a new profile. It is selected and unlocked.
    void created();

private:
    struct PendingCreate
    {
        QString handle;
        std::optional<ProfilePicture> picture;
        Password password;
        quint64 generation;
    };

    void startCreating(const std::shared_ptr<PendingCreate> &request);
    const ProfileSession *session() const { return m_sessions.session(m_selected); }
    std::optional<Profile> profile() const { return m_sessions.registry().profile(m_selected); }
    ProfileSettings settings() const;
    void changeSettings(const ProfileSettings &settings);
    void selectId(const QUuid &id);
    void onProfilesChanged();
    void onSessionChanged(const QUuid &id);
    void onUnlockRefused(const QUuid &id);
    void onCreateFinished(ProfileSessions::CreateResult result, const QUuid &id);

    ProfileSessions &m_sessions;
    ProfileSettingsStore &m_settings;
    ProfileListModel m_model;
    const Start m_start;
    QUuid m_selected;
    // Profiles that are being unlocked from here, and those that stayed locked at the last
    // try, until the next one. Another window doesn't show that.
    QSet<QUuid> m_unlocking;
    QSet<QUuid> m_refused;

    std::optional<ProfilePicture> m_newPicture;
    PictureProblem m_newPictureProblem = PictureProblem::None;
    CreateAttempt m_createAttempt = CreateIdle;
    // The profile that is being created is that of this window.
    bool m_createsHere = false;
    CreateDispatch m_createDispatch;
    LockDispatch m_lockDispatch;
    std::shared_ptr<PendingCreate> m_pendingCreate;
    quint64 m_createGeneration = 0;
};

} // namespace wakaba
