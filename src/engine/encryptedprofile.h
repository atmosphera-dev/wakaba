// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "contexts.h"
#include "openpages.h"
#include "password.h"
#include "profilebackend.h"
#include "profilesession.h"
#include "profilesettings.h"
#include "sitegate.h"

#include "include/alloy/alloy_profile.h"
#include "include/cef_request_context.h"

#include <QObject>
#include <QPointer>
#include <QThreadPool>
#include <QTimer>

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace wakaba {

// Native system-event mask; independent of idle locking.
int systemLockReasons(const AutoLock &autoLock);

// One part of a change. Whether it worked is what each of them returns; one that didn't can have
// done some of it.
struct ChangePart
{
    std::function<bool()> make;
    std::function<bool()> undo;
};
enum class Change {
    Made,
    // Everything is as it was.
    Undone,
    // Neither, so nobody knows what counts now.
    Broken,
};
// Makes all parts in their order, or none.
Change makeChange(const std::vector<ChangePart> &parts);

PasswordChange toPasswordChange(alloy_password_result_t result);
// Whether the profile can't be used after this until it was locked and unlocked again.
bool needsNewUnlock(PasswordChange change, alloy_profile_state_t state);

// The calls to Alloy that make things. Tests put their own in place.
struct AlloyCalls
{
    using ContextReady = std::function<void(bool ok, CefRefPtr<CefRequestContext> context)>;

    // These two take their time and run in a worker thread.
    std::function<CefRefPtr<AlloyProfile>(const QString &folder, const CefString &password)> create;
    std::function<CefRefPtr<AlloyProfile>(const QString &folder)> open;
    // So does this one. Tests leave it out, like an engine that can't do it.
    std::function<PasswordChange(CefRefPtr<AlloyProfile> profile, const CefString &current,
                                 const CefString &next)>
            changePassword;
    // Answers later. What is asked for in the context has to keep to the lists of sites.
    using Sites = std::shared_ptr<const SiteGate>;
    std::function<void(CefRefPtr<AlloyProfile> profile, Sites sites, ContextReady ready)>
            makeContext;
    // True promises an asynchronous UI-thread completion event. False means
    // no callback was queued, not a successful flush.
    std::function<bool(CefRefPtr<CefRequestContext>, std::function<void()>)> flushCookies;

    static AlloyCalls real();
};

// Times that only tests change.
struct ProfileTimes
{
    // How long a site is remembered after the last visit.
    std::chrono::seconds siteMemory = std::chrono::weeks(1);
    // In place of the time the profile's setting says.
    std::optional<std::chrono::milliseconds> idle;
    // After this, locking is said to have failed. It goes on all the same. Alloy itself gives
    // up when nothing could be written for 30 seconds, so it is not said before that.
    std::chrono::milliseconds lockPatience = std::chrono::seconds(35);
    std::chrono::milliseconds lockRetry = std::chrono::milliseconds(20);
    // So long after a page has changed, its cookies are saved.
    std::chrono::milliseconds cookiesUnsaved = std::chrono::seconds(1);
};

// One profile in Alloy, from its folder to the context its pages are opened in.
//
// It only counts as locked after Alloy said so while nothing was running that could
// still open it: an unlock that has not started yet doesn't know that a lock came.
class EncryptedProfile : public QObject
{
    Q_OBJECT

public:
    using Answer = ProfileBackend::Answer;

    // The workers must outlive this object.
    EncryptedProfile(QString folder, AlloyCalls alloy, ProfileTimes times, QThreadPool &workers,
                     QObject *parent = nullptr);
    // Nothing may be running any more; see release().
    ~EncryptedProfile() override;

    void create(Password password, Answer answer);
    void unlock(Password password, Answer answer);
    void lock(Answer answer);
    void lockGracefully(Answer answer);
    void changePassword(Password current, Password next, ProfileBackend::PasswordAnswer answer);

    bool isLocked() const { return m_phase == Phase::Locked; }
    bool hasPages() const { return !m_pages.isEmpty(); }

    // Null unless the profile is unlocked.
    BrowsingContext *context() const { return m_context; }
    // Null unless the profile is unlocked.
    CefRefPtr<AlloyProfile> unlocked() const;

    // Accepted deletion work belongs to this native unlock, not to its
    // visible BrowsingContext. Only a graceful lock lets that work drain.
    std::optional<quint64> beginRecordIntent();
    bool recordIntentCurrent(quint64 generation) const;
    void finishRecordIntent(quint64 generation);

    std::optional<ProfileSettings> settings() const;
    bool setSettings(const ProfileSettings &settings);

    // The kid does something, so the profile isn't idle.
    void noteActivity();

    // Alloy keeps new cookies in memory for half a minute. The desktop can be gone sooner, and
    // the program with it. This one has them written soon, this one now.
    void saveCookiesSoon();
    void saveCookies();

    // Lets go of Alloy's profile. To be called when it is locked, and before Alloy is
    // shut down. The profile can't be used after that.
    void release();
    // The same, and then deletes its folder. This one can be tried again.
    void remove(Answer answer);

signals:
    void contextChanged();
    // Alloy locked the profile without being asked. lock() can be called to learn when
    // that is finished. The reason is None for a lock that was asked for, was said to
    // have failed, and is finished after all.
    void lockedByItself(wakaba::ProfileSession::LockReason reason);
    // The last changes could not be written before the profile was locked.
    void changesLost();
    void locked();
    void pagesClosed();
    void recordIntentsRetired();

private:
    class LockHandler;

    enum class Phase {
        Locked,
        Opening,
        Open,
        Locking,
    };

    struct Opened
    {
        CefRefPtr<AlloyProfile> profile;
        // The profile was created, or the password was right.
        bool ok = false;
    };

    void startOpening(bool creating, std::function<Opened()> work, Answer answer);
    void finishOpening(bool creating, const Opened &opened, const Answer &answer);
    void finishContext(int opening, bool creating, CefRefPtr<CefRequestContext> context, bool ok,
                       const std::shared_ptr<SiteGate> &sites, const Answer &answer);
    void answerLater(const Answer &answer, bool ok);

    void finishChange(PasswordChange change, const ProfileBackend::PasswordAnswer &answer);

    void startLocking();
    // What counts now isn't what is saved.
    void lockForTrouble();
    void requestLock(Answer answer, bool graceful);
    void cancelGracefulLock();
    void retireRecordIntents();
    void finishFlushing(quint64 generation);
    void tryLock();
    void retryLock();
    void finishTry(alloy_site_settings_result_t result);
    void finishLocking();
    void giveLockAnswers(bool ok);
    void onLocked(alloy_profile_lock_reason_t reason, alloy_site_settings_result_t result);

    void dropContext();
    bool applyAutoLock(const AutoLock &autoLock);

    const QString m_folder;
    const AlloyCalls m_alloy;
    const ProfileTimes m_times;
    QThreadPool &m_workers;

    CefRefPtr<AlloyProfile> m_profile;
    CefRefPtr<LockHandler> m_handler;
    // The pages of this profile. Alloy closes them when it locks.
    OpenPages m_pages;
    QPointer<BrowsingContext> m_context;

    Phase m_phase = Phase::Locked;
    // Which time it is opened, for answers that come after the next one began.
    int m_opening = 0;
    // A worker is creating or unlocking the profile, or changing its password.
    bool m_working = false;
    // Tells the worker that nobody wants the result any more.
    std::shared_ptr<std::atomic<bool>> m_cancelled;
    // Goes up with every try, so that only the answer to the last one counts.
    int m_try = 0;
    std::vector<Answer> m_lockAnswers;
    // Somebody was told that locking failed, and nothing else since.
    bool m_saidFailed = false;
    bool m_gracefulLock = false;
    bool m_flushStarted = false;
    bool m_flushDone = false;
    bool m_hadContext = false;
    quint64 m_flushGeneration = 0;
    CefRefPtr<CefRequestContext> m_flushContext;
    quint64 m_recordGeneration = 0;
    int m_recordIntents = 0;
    QTimer m_patience;
    QTimer m_retry;
    QTimer m_untilSaving;
};

} // namespace wakaba
