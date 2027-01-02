// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "profilebackend.h"
#include "profilescontroller.h"
#include "profilesettings.h"

#include <QHash>
#include <QObject>
#include <QString>
#include <QTemporaryDir>
#include <QtQmlIntegration/qqmlintegration.h>

#include <functional>

namespace wakaba {

// A backend that encrypts nothing, but remembers which password belongs to which
// profile. It answers after a while, like the real one.
class RememberingBackend : public QObject, public ProfileBackend
{
    Q_OBJECT

public:
    using QObject::QObject;

    void create(const QString &folder, Password password, Answer answer) override;
    void unlock(const QString &folder, Password password, Answer answer) override;
    void lock(const QString &folder, Answer answer) override;
    void remove(const QString &folder, Answer answer) override;
    bool canChangePassword() const override { return canChange; }
    void changePassword(const QString &folder, Password current, Password next,
                        PasswordAnswer answer) override;

    QHash<QString, QString> passwords;
    // Every password that got here, in this order.
    QStringList received;
    int delay = 0;
    bool refusesToCreate = false;
    bool failsToLock = false;
    bool failsToRemove = false;
    // False like an engine that has no call for it.
    bool canChange = true;
    // In place of Done.
    PasswordChange changeEndsWith = PasswordChange::Done;
    // What the engine does before it says how a change has ended.
    std::function<void()> beforeChangeEnds;

private:
    void answerLater(const Answer &answer, bool ok);
};

// Settings in memory, only there while the profile is unlocked.
class FakeSettingsStore : public ProfileSettingsStore
{
public:
    explicit FakeSettingsStore(const ProfileSessions &sessions) : m_sessions(sessions) { }

    std::optional<ProfileSettings> settings(const QUuid &id) const override;
    bool setSettings(const QUuid &id, const ProfileSettings &settings) override;

    bool failsToStore = false;

private:
    const ProfileSessions &m_sessions;
    QHash<QUuid, ProfileSettings> m_settings;
};

// Profiles in a folder that is deleted afterwards, with all of the real code but the
// encryption.
class FakeProfiles : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(wakaba::ProfilesController *controller READ controller CONSTANT)
    Q_PROPERTY(int delay READ delay WRITE setDelay NOTIFY delayChanged)
    Q_PROPERTY(bool failsToLock MEMBER failsToLock WRITE setFailsToLock NOTIFY failsToLockChanged)
    Q_PROPERTY(bool refusesToCreate READ refusesToCreate WRITE setRefusesToCreate NOTIFY
                       refusesToCreateChanged)
    Q_PROPERTY(bool failsToRemove READ failsToRemove WRITE setFailsToRemove NOTIFY
                       failsToRemoveChanged)
    Q_PROPERTY(bool failsToStore READ failsToStore WRITE setFailsToStore NOTIFY failsToStoreChanged)

public:
    explicit FakeProfiles(QObject *parent = nullptr) : QObject(parent) { }

    ProfilesController *controller() { return &m_controller; }
    int delay() const { return m_backend.delay; }
    void setDelay(int delay);
    void setFailsToLock(bool fails);
    bool refusesToCreate() const { return m_backend.refusesToCreate; }
    void setRefusesToCreate(bool refuses);
    bool failsToRemove() const { return m_backend.failsToRemove; }
    void setFailsToRemove(bool fails);
    bool failsToStore() const { return m_settings.failsToStore; }
    void setFailsToStore(bool fails);

    // Adds a locked profile, as if it was made earlier. The first one is selected.
    Q_INVOKABLE void add(const QString &handle, const QString &password);
    Q_INVOKABLE void lockAll() { m_sessions.lockAll(ProfileSession::LockReason::Kid); }
    // Locks a profile; for the reasons see ProfileSession::LockReason.
    Q_INVOKABLE void lock(const QString &handle, int reason);
    Q_INVOKABLE QStringList receivedPasswords() const { return m_backend.received; }
    // The address of a new file with a picture, or with something else.
    Q_INVOKABLE QUrl pictureFile(bool usable = true);

    RememberingBackend &backend() { return m_backend; }
    ProfileSessions &sessions() { return m_sessions; }

    bool failsToLock = false;

signals:
    void delayChanged();
    void failsToLockChanged();
    void refusesToCreateChanged();
    void failsToRemoveChanged();
    void failsToStoreChanged();

private:
    QTemporaryDir m_directory;
    RememberingBackend m_backend;
    ProfileRegistry m_registry{m_directory.path()};
    ProfileSessions m_sessions{m_registry, m_backend};
    FakeSettingsStore m_settings{m_sessions};
    ProfilesController m_controller{m_sessions, m_settings};
};

} // namespace wakaba
