// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "profilebackend.h"
#include "profilesession.h"
#include "profilesettings.h"
#include "siterecords.h"

#include <QObject>
#include <QUuid>

#include <functional>
#include <memory>

namespace wakaba {

class BrowsingContext;
class EncryptedProfile;
struct AlloyCalls;
struct ProfileTimes;

// The password profiles, encrypted by Alloy. The folder of a profile has to be named
// by its id.
//
// A profile can also be locked by Alloy: when it isn't used, when the computer sleeps
// or its screen is locked, and when it can't be read or written any more.
class AlloyProfileBackend : public QObject,
                            public ProfileBackend,
                            public ProfileSettingsStore,
                            public SiteRecords
{
    Q_OBJECT

public:
    explicit AlloyProfileBackend(QObject *parent = nullptr);
    // For tests.
    AlloyProfileBackend(const AlloyCalls &alloy, const ProfileTimes &times,
                        QObject *parent = nullptr);
    ~AlloyProfileBackend() override;

    // Alloy is initialized, so requests can be answered.
    void start();
    // Waits until the pages are closed, which somebody else has to have begun, and until
    // every profile is locked. Nothing can be asked after it.
    void finish();

    void create(const QString &folder, Password password, Answer answer) override;
    void unlock(const QString &folder, Password password, Answer answer) override;
    void lock(const QString &folder, Answer answer) override;
    void lockGracefully(const QString &folder, Answer answer) override;
    bool canChangePassword() const override;
    void changePassword(const QString &folder, Password current, Password next,
                        PasswordAnswer answer) override;
    void remove(const QString &folder, Answer answer) override;

    // Has the new cookies of all open profiles written now, and not some time later.
    void saveCookies();

    // Where the pages of an unlocked profile are opened. Null for every other one.
    // Every unlock makes a new one, and it is gone as soon as locking begins.
    BrowsingContext *context(const QUuid &profile) const;

    std::optional<ProfileSettings> settings(const QUuid &profile) const override;
    bool setSettings(const QUuid &profile, const ProfileSettings &settings) override;

    void list(const QUuid &profile, Listed listed) override;
    void details(const QUuid &profile, const QString &site, Detailed detailed) override;
    std::chrono::seconds memoryTime() const override;
    void forget(const QUuid &profile, const QString &site, Forgotten forgotten) override;
    void forgetAll(const QUuid &profile, Forgotten forgotten) override;

signals:
    void contextChanged(const QUuid &profile);
    // Has to go to ProfileSessions::backendLocked().
    void lockedByItself(const QUuid &profile, wakaba::ProfileSession::LockReason reason);
    // The disk was full, for example. The profile is locked, without what was done last.
    void changesLost(const QUuid &profile);

private:
    struct Private;

    EncryptedProfile *profileIn(const QString &folder);
    void whenStarted(std::function<void()> request);
    void askForRecords(const QUuid &profile, const Listed &listed, int triesLeft,
                       const std::function<bool()> &current);
    void askForDetails(const QUuid &profile, const QString &site, const Detailed &detailed,
                       int triesLeft, const std::function<bool()> &current);
    std::function<bool()> recordGeneration(const QUuid &profile) const;
    void startDeletion(const QUuid &profile, const QString &address, bool all, Forgotten forgotten);
    void cancelDeletions();

    std::unique_ptr<Private> d;
};

} // namespace wakaba
