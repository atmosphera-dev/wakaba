// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "passwordhandover.h"
#include "profilelistmodel.h"
#include "profilepicture.h"
#include "profilesessions.h"
#include "profilesettings.h"

#include <QAbstractItemModel>
#include <QHash>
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
    // See Profile::colorId. Also while it is locked.
    Q_PROPERTY(QString colorId READ colorId NOTIFY selectedChanged)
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

    // Changing its handle and deleting it. Its id, as a text, and what went wrong at the last
    // try, in words. A profile that is half deleted can't be unlocked, only deleted again.
    Q_PROPERTY(QString profileId READ profileId NOTIFY selectedChanged)
    Q_PROPERTY(bool halfDeleted READ isHalfDeleted NOTIFY managementChanged)
    Q_PROPERTY(bool removing READ isRemoving NOTIFY managementChanged)
    Q_PROPERTY(QString managementProblem READ managementProblem NOTIFY managementChanged)

    // Whether the engine can change passwords at all, whether that of this profile is being
    // changed, in whatever window, and how it ended. Its settings say that where it was asked
    // for, and its lock page everywhere, until it is unlocked again.
    Q_PROPERTY(bool canChangePassword READ canChangePassword CONSTANT)
    Q_PROPERTY(bool changingPassword READ isChangingPassword NOTIFY passwordChangeChanged)
    Q_PROPERTY(int passwordResult READ passwordResult NOTIFY passwordChangeChanged)
    Q_PROPERTY(int lockedPasswordResult READ lockedPasswordResult NOTIFY passwordChangeChanged)

    // Its settings, or the defaults while it is locked. 0 minutes means never.
    Q_PROPERTY(QList<int> lockChoices READ lockChoices CONSTANT)
    Q_PROPERTY(int lockMinutes READ lockMinutes NOTIFY settingsChanged)
    Q_PROPERTY(bool lockWithComputer READ lockWithComputer NOTIFY settingsChanged)
    Q_PROPERTY(bool popupNotice READ popupNotice NOTIFY settingsChanged)

    // The profile that is being made; see CreateProfilePage.
    Q_PROPERTY(QUrl newPicture READ newPicture NOTIFY newProfileChanged)
    Q_PROPERTY(QString newIconId READ newIconId NOTIFY newProfileChanged)
    Q_PROPERTY(QString newColorId READ newColorId NOTIFY newProfileChanged)
    Q_PROPERTY(int newPictureProblem READ newPictureProblem NOTIFY newProfileChanged)
    Q_PROPERTY(int createAttempt READ createAttempt NOTIFY newProfileChanged)

public:
    // In the order of LockPage.Attempt.
    enum UnlockAttempt { UnlockIdle, UnlockChecking, UnlockRefused };
    Q_ENUM(UnlockAttempt)
    // In the order of CreateProfilePage.Attempt.
    enum CreateAttempt { CreateIdle, CreateWorking, CreateFailed };
    Q_ENUM(CreateAttempt)
    // None, and then in the order of PasswordChange.
    enum PasswordResult {
        PasswordNone,
        PasswordDone,
        PasswordWrong,
        PasswordFailed,
        PasswordUnknown,
    };
    Q_ENUM(PasswordResult)

    // Both must outlive this object.
    ProfilesController(ProfileSessions &sessions, ProfileSettingsStore &settings,
                       QObject *parent = nullptr);
    ~ProfilesController() override;

    using CreateDispatch = std::function<void(std::function<void()>)>;
    // The application supplies a frame boundary; non-visual consumers use the
    // default queued dispatch. The controller never knows its window.
    void setCreateDispatch(CreateDispatch dispatch);
    void cancelPendingCreate();
    // Icons that something else in the bar has. A new profile gets another one by itself, as long
    // as there is any.
    void setOtherIcons(const QSet<QString> &icons);

    QAbstractItemModel *profiles() { return &m_model; }
    bool hasProfiles() const { return m_model.rowCount() > 0; }
    bool canLockAll() const { return !m_sessions.allLocked(); }

    QUuid selected() const { return m_selected; }
    // Null for none: the window shows something else than a password profile.
    Q_INVOKABLE void show(const QUuid &id) { selectId(id); }
    // Null if there is no profile with this handle.
    Q_INVOKABLE QUuid idOf(const QString &handle) const;
    // Whether this handle is that of the profile with this id, as a text.
    Q_INVOKABLE bool isHandleOf(const QString &handle, const QString &id) const;
    QString handle() const;
    QUrl picture() const;
    QString iconId() const;
    QString colorId() const;
    bool isLocked() const;
    int lockProgress() const;
    int lockReason() const;
    int idleMinutes() const;
    int unlockAttempt() const;
    bool changesLost() const { return m_sessions.changesLost(m_selected); }

    QString profileId() const;
    bool isHalfDeleted() const { return m_sessions.isHalfDeleted(m_selected); }
    bool isRemoving() const { return m_sessions.isRemoving(m_selected); }
    QString managementProblem() const { return m_managementProblem; }

    bool canChangePassword() const { return m_sessions.canChangePassword(); }
    bool isChangingPassword() const { return m_sessions.isChangingPassword(m_selected); }
    int passwordResult() const { return m_passwordResults.value(m_selected, PasswordNone); }
    int lockedPasswordResult() const;

    QList<int> lockChoices() const;
    int lockMinutes() const { return toMinutes(settings().autoLock.time); }
    bool lockWithComputer() const { return settings().autoLock.withComputer; }
    bool popupNotice() const { return settings().popupNotice; }

    QUrl newPicture() const;
    QString newIconId() const;
    QString newColorId() const { return m_newColorId; }
    int newPictureProblem() const { return int(m_newPictureProblem); }
    int createAttempt() const { return m_createAttempt; }

    Q_INVOKABLE void unlock(wakaba::PasswordHandover *password);
    // At once and without a question. Whoever shows its pages has to ask first.
    Q_INVOKABLE void lock();

    Q_INVOKABLE void setLockMinutes(int minutes);
    Q_INVOKABLE void setLockWithComputer(bool on);
    Q_INVOKABLE void setPopupNotice(bool on);

    // Why a new profile can't have this handle; see CreateProfilePage.HandleProblem.
    Q_INVOKABLE int handleProblem(const QString &handle) const;
    // The same for another handle of the selected profile.
    Q_INVOKABLE int newHandleProblem(const QString &handle) const;
    // Both only do something while the selected profile is this one and still has this handle.
    // To delete the rest of a half deleted one, its id is enough.
    Q_INVOKABLE bool rename(const QString &id, const QString &handle, const QString &newHandle);
    // Only for the selected profile, and only while it is unlocked and nothing else is being
    // done to it. Takes both passwords in any case. passwordResult then says how it ended.
    Q_INVOKABLE void changePassword(const QString &id, wakaba::PasswordHandover *current,
                                    wakaba::PasswordHandover *next);
    Q_INVOKABLE void forgetPasswordResult();
    // At once and without a question. Whoever calls it has asked.
    Q_INVOKABLE void remove(const QString &id, const QString &handle);
    Q_INVOKABLE void forgetManagementProblem();
    // Takes the picture in a file. If it can't be used, the one there is stays.
    Q_INVOKABLE void choosePicture(const QUrl &file);
    Q_INVOKABLE void chooseIcon(const QString &id);
    Q_INVOKABLE bool setIcon(const QString &id);
    // An empty one goes with the picture.
    Q_INVOKABLE void chooseColor(const QString &id);
    Q_INVOKABLE bool setColor(const QString &id);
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
    void managementChanged();
    void passwordChangeChanged();
    // From here, not from another window.
    void unlockStarted(const QUuid &id);
    void createStarted();
    // There is a new profile, and it is unlocked.
    void created(const QUuid &id);

private:
    struct PendingCreate
    {
        QString handle;
        std::optional<ProfilePicture> picture;
        QString colorId;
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
    void onRemoveFinished(ProfileSessions::RemoveResult result, const QUuid &id);
    bool isSelected(const QString &id, const QString &handle) const;
    void setManagementProblem(const QString &problem);
    static QString busyWithPassword();
    void setPasswordResult(const QUuid &id, PasswordResult result);
    void onCreateFinished(ProfileSessions::CreateResult result, const QUuid &id);

    ProfileSessions &m_sessions;
    ProfileSettingsStore &m_settings;
    ProfileListModel m_model;
    QUuid m_selected;
    // Profiles that are being unlocked from here, and those that stayed locked at the last
    // try, until the next one. Another window doesn't show that.
    QSet<QUuid> m_unlocking;
    QSet<QUuid> m_refused;
    // Of the selected profile, and only here.
    QString m_managementProblem;
    // Of changes that were asked for here. One that ends while something else is selected waits
    // until its profile is selected again.
    QHash<QUuid, PasswordResult> m_passwordResults;

    QSet<QString> m_otherIcons;
    std::optional<ProfilePicture> m_newPicture;
    QString m_newColorId;
    PictureProblem m_newPictureProblem = PictureProblem::None;
    CreateAttempt m_createAttempt = CreateIdle;
    // The profile that is being created is that of this window.
    bool m_createsHere = false;
    CreateDispatch m_createDispatch;
    std::shared_ptr<PendingCreate> m_pendingCreate;
    quint64 m_createGeneration = 0;
};

} // namespace wakaba
