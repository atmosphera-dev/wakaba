// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "encryptedprofile.h"

#include "contexts_p.h"
#include "deletefiles.h"
#include "profilepreferences.h"
#include "siterequests.h"

#include "include/alloy/alloy_request_context.h"
#include "include/cef_cookie.h"

#include <QDir>
#include <QFileInfo>

#include <utility>

namespace wakaba {

using LockReason = ProfileSession::LockReason;

namespace {

class ContextReply : public AlloyRequestContextCallback
{
public:
    explicit ContextReply(AlloyCalls::ContextReady ready) : m_ready(std::move(ready)) { }

    void OnComplete(alloy_site_settings_result_t result,
                    CefRefPtr<CefRequestContext> context) override
    {
        m_ready(result == ALLOY_SETTINGS_OK && context, context);
    }

private:
    const AlloyCalls::ContextReady m_ready;

    IMPLEMENT_REFCOUNTING(ContextReply);
};

class LockReply : public AlloyProfileLockCallback
{
public:
    explicit LockReply(std::function<void(alloy_site_settings_result_t)> locked)
        : m_locked(std::move(locked))
    {
    }

    void OnComplete(alloy_site_settings_result_t result) override { m_locked(result); }

private:
    const std::function<void(alloy_site_settings_result_t)> m_locked;

    IMPLEMENT_REFCOUNTING(LockReply);
};

class DamageReply : public AlloySiteRecordDetailsCallback
{
public:
    explicit DamageReply(std::function<void(bool isDamaged)> answer) : m_answer(std::move(answer))
    {
    }

    void OnComplete(alloy_site_settings_result_t result, CefRefPtr<AlloySiteRecordDetails>) override
    {
        m_answer(result == ALLOY_SETTINGS_INTEGRITY);
    }

private:
    const std::function<void(bool isDamaged)> m_answer;

    IMPLEMENT_REFCOUNTING(DamageReply);
};

class FlushReply : public CefCompletionCallback
{
public:
    explicit FlushReply(std::function<void()> completed) : m_completed(std::move(completed)) { }

    void OnComplete() override { m_completed(); }

private:
    const std::function<void()> m_completed;
    IMPLEMENT_REFCOUNTING(FlushReply);
};

// The same memory, not a copy of it. Alloy overwrites what it makes of it.
CefString borrowed(const Password &password)
{
    const QStringView text = password.text();
    return CefString(text.utf16(), size_t(text.size()), false);
}

bool remembersSitesFor(AlloyProfile &profile, std::chrono::seconds time)
{
    int64_t seconds = 0;
    int start = -1;
    return profile.GetDecaySettings(seconds, start) && seconds == time.count()
            && start == ALLOY_DECAY_SINCE_LAST_VISIT;
}

// Alloy forgets nothing by itself unless it is told to.
bool makeRememberSitesFor(AlloyProfile &profile, std::chrono::seconds time)
{
    return remembersSitesFor(profile, time)
            || (profile.SetDecaySettings(time.count(), ALLOY_DECAY_SINCE_LAST_VISIT)
                && remembersSitesFor(profile, time));
}

LockReason toLockReason(alloy_profile_lock_reason_t reason)
{
    switch (reason) {
    case ALLOY_LOCK_BROWSER_CLOSE:
        return LockReason::Closing;
    case ALLOY_LOCK_IDLE:
        return LockReason::Idle;
    case ALLOY_LOCK_SLEEP:
        return LockReason::Sleep;
    case ALLOY_LOCK_SCREEN:
        return LockReason::ScreenLock;
    case ALLOY_LOCK_USER_SWITCH:
        return LockReason::UserSwitch;
    case ALLOY_LOCK_EXPLICIT:
        break;
    }
    // Nobody asked, so this is Alloy closing a profile it can't read or write.
    return LockReason::Trouble;
}

// Whether the profile was locked although not everything could be written.
bool isLoss(alloy_site_settings_result_t result)
{
    return result == ALLOY_SETTINGS_IO || result == ALLOY_SETTINGS_INTEGRITY
            || result == ALLOY_SETTINGS_INVALID;
}

} // namespace

AlloyCalls AlloyCalls::real()
{
    AlloyCalls calls;
    calls.create = [](const QString &folder, const CefString &password) {
        return AlloyCreateProfile(folder.toStdString(), password);
    };
    calls.open = [](const QString &folder) { return AlloyOpenProfile(folder.toStdString()); };
    calls.changePassword = [](CefRefPtr<AlloyProfile> profile, const CefString &current,
                              const CefString &next) {
        return toPasswordChange(profile->ChangePassword(current, next));
    };
    calls.makeContext = [](CefRefPtr<AlloyProfile> profile, Sites sites, ContextReady ready) {
        if (!AlloyCreateEncryptedRequestContext(profile, siteContextHandler(std::move(sites)),
                                                new ContextReply(ready)))
            ready(false, nullptr);
    };
    calls.flushCookies = [](CefRefPtr<CefRequestContext> context, std::function<void()> completed) {
        const auto manager = context ? context->GetCookieManager(nullptr) : nullptr;
        return manager && manager->FlushStore(new FlushReply(std::move(completed)));
    };
    return calls;
}

class EncryptedProfile::LockHandler : public AlloyProfileLockHandler
{
public:
    LockHandler(EncryptedProfile *owner, int opening) : m_owner(owner), m_opening(opening) { }

    // Alloy can keep the handler longer than its owner exists.
    void release() { m_owner = nullptr; }

    void OnLocked(alloy_profile_lock_reason_t reason, alloy_site_settings_result_t result) override
    {
        if (m_owner && m_owner->m_opening == m_opening)
            m_owner->onLocked(reason, result);
    }

    void OnLockTriggersChanged(int) override { }

private:
    EncryptedProfile *m_owner;
    const int m_opening;

    IMPLEMENT_REFCOUNTING(LockHandler);
};

EncryptedProfile::EncryptedProfile(QString folder, AlloyCalls alloy, ProfileTimes times,
                                   QThreadPool &workers, QObject *parent)
    : QObject(parent),
      m_folder(std::move(folder)),
      m_alloy(std::move(alloy)),
      m_times(times),
      m_workers(workers),
      m_handler(new LockHandler(this, 0))
{
    m_patience.setSingleShot(true);
    connect(&m_patience, &QTimer::timeout, this, [this] {
        m_saidFailed = true;
        giveLockAnswers(false);
    });
    connect(&m_pages, &OpenPages::allClosed, this, &EncryptedProfile::pagesClosed);
    connect(&m_pages, &OpenPages::allClosed, this, &EncryptedProfile::tryLock);
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &EncryptedProfile::tryLock);
    m_untilSaving.setSingleShot(true);
    connect(&m_untilSaving, &QTimer::timeout, this, &EncryptedProfile::saveCookies);
}

EncryptedProfile::~EncryptedProfile()
{
    m_handler->release();
}

void EncryptedProfile::create(Password password, Answer answer)
{
    if (m_phase != Phase::Locked || m_profile) {
        answerLater(answer, false);
        return;
    }
    const auto work = [folder = m_folder, create = m_alloy.create, time = m_times.siteMemory,
                       password = std::make_shared<Password>(std::move(password))]() -> Opened {
        const QFileInfo info(folder);
        if (info.exists() || info.isSymLink())
            return {};
        CefRefPtr<AlloyProfile> profile = create(folder, borrowed(*password));
        password->wipe();
        if (profile && makeRememberSitesFor(*profile, time))
            return {profile, true};
        if (profile)
            profile->Lock();
        profile = nullptr;
        // There was nothing here before, and nobody ever had a profile in it.
        QDir(folder).removeRecursively();
        return {};
    };
    startOpening(true, work, std::move(answer));
}

void EncryptedProfile::unlock(Password password, Answer answer)
{
    if (m_phase != Phase::Locked) {
        answerLater(answer, false);
        return;
    }
    m_cancelled = std::make_shared<std::atomic<bool>>(false);
    const auto work = [folder = m_folder, open = m_alloy.open, profile = m_profile,
                       time = m_times.siteMemory, cancelled = m_cancelled,
                       password = std::make_shared<Password>(std::move(password))]() -> Opened {
        // The same profile is unlocked again and again. A new one could be refused,
        // because Alloy lets go of the folder some time after the old one is gone.
        const CefRefPtr<AlloyProfile> opened = profile ? profile : open(folder);
        const bool ok = opened && !*cancelled && opened->UnlockWithPassword(borrowed(*password));
        password->wipe();
        // finishOpening() locks a profile that was unlocked but is not ok.
        return {opened, ok && makeRememberSitesFor(*opened, time)};
    };
    startOpening(false, work, std::move(answer));
}

void EncryptedProfile::changePassword(Password current, Password next,
                                      ProfileBackend::PasswordAnswer answer)
{
    if (m_phase != Phase::Open || m_working || !m_alloy.changePassword) {
        QMetaObject::invokeMethod(
                this, [answer] { answer(PasswordChange::Failed); }, Qt::QueuedConnection);
        return;
    }
    m_working = true;
    m_cancelled = std::make_shared<std::atomic<bool>>(false);
    m_workers.start([this, change = m_alloy.changePassword, profile = m_profile,
                     cancelled = m_cancelled, answer = std::move(answer),
                     current = std::make_shared<Password>(std::move(current)),
                     next = std::make_shared<Password>(std::move(next))] {
        // Nothing has been changed yet when a lock came first.
        const PasswordChange result = *cancelled
                ? PasswordChange::Failed
                : change(profile, borrowed(*current), borrowed(*next));
        current->wipe();
        next->wipe();
        QMetaObject::invokeMethod(
                this, [this, answer, result] { finishChange(result, answer); },
                Qt::QueuedConnection);
    });
}

PasswordChange toPasswordChange(alloy_password_result_t result)
{
    switch (result) {
    case ALLOY_PASSWORD_CHANGED:
        return PasswordChange::Done;
    case ALLOY_PASSWORD_WRONG:
        return PasswordChange::WrongPassword;
    case ALLOY_PASSWORD_LOCKED:
    case ALLOY_PASSWORD_FAILED:
        return PasswordChange::Failed;
    case ALLOY_PASSWORD_UNCERTAIN:
        break;
    }
    return PasswordChange::Unknown;
}

bool needsNewUnlock(PasswordChange change, alloy_profile_state_t state)
{
    return change == PasswordChange::Unknown || state == ALLOY_PROFILE_ERROR;
}

void EncryptedProfile::finishChange(PasswordChange change,
                                    const ProfileBackend::PasswordAnswer &answer)
{
    m_working = false;
    if (m_phase != Phase::Open) {
        answer(change);
        // A lock has waited for this.
        tryLock();
        return;
    }
    const alloy_profile_state_t state = m_profile->GetState();
    if (needsNewUnlock(change, state)) {
        // The lock page says which password counts, so the lock comes first.
        lockForTrouble();
    } else if (state != ALLOY_PROFILE_UNLOCKED) {
        // Alloy is locking it by itself and tells that in a moment. The same goes for this lock.
        connect(
                this, &EncryptedProfile::contextChanged, this, [answer, change] { answer(change); },
                Qt::ConnectionType(Qt::QueuedConnection | Qt::SingleShotConnection));
        return;
    }
    answer(change);
}

void EncryptedProfile::lock(Answer answer)
{
    requestLock(std::move(answer), false);
}

void EncryptedProfile::lockGracefully(Answer answer)
{
    requestLock(std::move(answer), true);
}

void EncryptedProfile::requestLock(Answer answer, bool graceful)
{
    if (m_phase == Phase::Locked) {
        answerLater(answer, true);
        return;
    }
    m_lockAnswers.push_back(std::move(answer));
    m_saidFailed = false;
    const bool isAsked = m_patience.isActive();
    if (!isAsked)
        m_patience.start(m_times.lockPatience);
    if (m_phase != Phase::Locking) {
        m_gracefulLock = graceful;
        startLocking();
    } else if (!graceful && m_gracefulLock) {
        cancelGracefulLock();
        tryLock();
    } else if (!isAsked) {
        tryLock();
    }
}

CefRefPtr<AlloyProfile> EncryptedProfile::unlocked() const
{
    return m_phase == Phase::Open ? m_profile : nullptr;
}

std::optional<quint64> EncryptedProfile::beginRecordIntent()
{
    if (m_phase != Phase::Open || !m_profile || m_profile->GetState() != ALLOY_PROFILE_UNLOCKED)
        return std::nullopt;
    ++m_recordIntents;
    return m_recordGeneration;
}

bool EncryptedProfile::recordIntentCurrent(quint64 generation) const
{
    return generation == m_recordGeneration
            && (m_phase == Phase::Open || (m_phase == Phase::Locking && m_gracefulLock))
            && m_profile && m_profile->GetState() == ALLOY_PROFILE_UNLOCKED;
}

void EncryptedProfile::finishRecordIntent(quint64 generation)
{
    if (generation != m_recordGeneration || m_recordIntents == 0)
        return;
    --m_recordIntents;
    if (m_recordIntents == 0 && m_phase == Phase::Locking && m_gracefulLock) {
        // Leave the native deletion callback before asking it to flush/lock.
        QMetaObject::invokeMethod(
                this,
                [this, generation] {
                    if (generation == m_recordGeneration)
                        tryLock();
                },
                Qt::QueuedConnection);
    }
}

void EncryptedProfile::retireRecordIntents()
{
    ++m_recordGeneration;
    m_recordIntents = 0;
    emit recordIntentsRetired();
}

std::optional<ProfileSettings> EncryptedProfile::settings() const
{
    if (!m_context || !m_context->isReady())
        return std::nullopt;
    return profilepreferences::read(m_context->native().context);
}

Change makeChange(const std::vector<ChangePart> &parts)
{
    for (auto part = parts.begin(); part != parts.end(); ++part) {
        if (part->make())
            continue;
        // The newest first, and all of them, whatever becomes of the others.
        bool isUndone = true;
        for (auto made = std::make_reverse_iterator(std::next(part)); made != parts.rend(); ++made)
            isUndone = made->undo() && isUndone;
        return isUndone ? Change::Undone : Change::Broken;
    }
    return Change::Made;
}

bool EncryptedProfile::setSettings(const ProfileSettings &settings)
{
    const auto before = this->settings();
    if (!before)
        return false;
    const CefRefPtr<CefRequestContext> native = m_context->native().context;
    const auto write = [native](const ProfileSettings &values) {
        return [native, values] { return profilepreferences::write(native, values); };
    };
    const auto lockAfter = [this](const AutoLock &time) {
        return [this, time] { return applyAutoLock(time); };
    };
    const auto tell = [native](const SiteLists &sites) {
        return [native, sites] { return tellEngine(native, sites); };
    };
    std::vector<ChangePart> parts{
            {write(settings), write(*before)},
            // A saved choice is not applied if Alloy refuses its runtime policy.
            {lockAfter(settings.autoLock), lockAfter(before->autoLock)},
    };
    const bool isOther = settings.sites != before->sites;
    if (isOther)
        parts.push_back({tell(settings.sites), tell(before->sites)});
    const Change change = makeChange(parts);
    if (change == Change::Made && isOther)
        m_context->setSites(settings.sites);
    if (change == Change::Made)
        m_context->setSavedStartPage(settings.startPage.toUtf8());
    // Unlocking applies what is saved. Not from inside of this, because whoever asked goes with
    // the pages.
    if (change == Change::Broken)
        QMetaObject::invokeMethod(this, &EncryptedProfile::lockForTrouble, Qt::QueuedConnection);
    return change == Change::Made;
}

void EncryptedProfile::lockForTrouble()
{
    if (m_phase != Phase::Open)
        return;
    lock([](bool) { });
    emit lockedByItself(LockReason::Trouble);
}

void EncryptedProfile::noteActivity()
{
    if (m_phase == Phase::Open)
        m_profile->NotifyUserActivity();
}

// Not later with every change, or a page that never rests would keep its cookies unsaved.
void EncryptedProfile::saveCookiesSoon()
{
    if (m_phase == Phase::Open && !m_untilSaving.isActive())
        m_untilSaving.start(m_times.cookiesUnsaved);
}

void EncryptedProfile::saveCookies()
{
    m_untilSaving.stop();
    // A lock saves them itself.
    if (m_phase == Phase::Open && m_alloy.flushCookies)
        m_alloy.flushCookies(m_context->native().context, [] { });
}

void EncryptedProfile::release()
{
    Q_ASSERT(m_phase == Phase::Locked && !m_working);
    if (!m_profile)
        return;
    m_profile->SetAutoLock(0, nullptr);
    // The last reference writes to the disk when it goes.
    m_workers.start([profile = std::move(m_profile)]() mutable { profile = nullptr; });
    m_profile = nullptr;
}

void EncryptedProfile::remove(Answer answer)
{
    if (m_phase != Phase::Locked || m_working) {
        answerLater(answer, false);
        return;
    }
    if (m_profile)
        m_profile->SetAutoLock(0, nullptr);
    m_workers.start([this, folder = m_folder, profile = std::exchange(m_profile, nullptr),
                     answer = std::move(answer)]() mutable {
        // Before that, because the last reference writes to the disk when it goes.
        profile = nullptr;
        answerLater(answer, deleteWhatIsAt(folder));
    });
}

void EncryptedProfile::startOpening(bool creating, std::function<Opened()> work, Answer answer)
{
    cancelGracefulLock();
    m_phase = Phase::Opening;
    ++m_opening;
    ++m_try;
    m_handler->release();
    m_handler = new LockHandler(this, m_opening);
    // A retained profile may still have its previous unlock's off policy.
    // Protect this opening before the worker can unlock it.
    if (m_profile && !applyAutoLock({})) {
        m_phase = Phase::Locked;
        answerLater(answer, false);
        emit locked();
        return;
    }
    m_working = true;
    m_workers.start([this, creating, work = std::move(work), answer = std::move(answer)]() mutable {
        const Opened opened = work();
        // The password goes away here, and not when somebody deletes this function.
        work = nullptr;
        QMetaObject::invokeMethod(
                this, [this, creating, opened, answer] { finishOpening(creating, opened, answer); },
                Qt::QueuedConnection);
    });
}

void EncryptedProfile::finishOpening(bool creating, const Opened &opened, const Answer &answer)
{
    m_working = false;
    m_profile = opened.profile;
    if (m_phase == Phase::Locking) {
        // A created profile exists, even if nobody wants it open any more.
        answer(creating && opened.ok);
        tryLock();
        return;
    }
    if (!opened.ok) {
        if (m_profile && m_profile->GetState() != ALLOY_PROFILE_LOCKED) {
            // It may be open. The refusal says that it is locked, so it has to wait.
            m_lockAnswers.push_back([answer](bool) { answer(false); });
            startLocking();
            return;
        }
        m_phase = Phase::Locked;
        answer(false);
        emit locked();
        return;
    }

    // Until the encrypted choice is known, an extra password is safer than
    // leaving a profile open across a system event.
    if (!applyAutoLock({})) {
        finishContext(m_opening, creating, nullptr, false, {}, answer);
        return;
    }
    const auto sites = std::make_shared<SiteGate>();
    // Until the lists are known.
    sites->setLists({.unreadable = QStringLiteral("not read yet")});
    m_alloy.makeContext(m_profile, sites,
                        [self = QPointer(this), opening = m_opening, creating, sites,
                         answer](bool ok, CefRefPtr<CefRequestContext> context) {
                            if (self)
                                self->finishContext(opening, creating, context, ok, sites, answer);
                        });
}

void EncryptedProfile::finishContext(int opening, bool creating,
                                     CefRefPtr<CefRequestContext> context, bool ok,
                                     const std::shared_ptr<SiteGate> &sites, const Answer &answer)
{
    if (m_phase != Phase::Opening || m_opening != opening) {
        // Locked in the meantime.
        answer(creating);
        return;
    }
    const auto stored =
            context ? profilepreferences::read(context) : std::optional(ProfileSettings());
    if (!ok || m_profile->GetState() != ALLOY_PROFILE_UNLOCKED || !stored
        || !applyAutoLock(stored->autoLock) || (context && !tellEngine(context, stored->sites))) {
        if (creating) {
            // The profile exists, but can't be used now.
            startLocking();
            answer(true);
            emit lockedByItself(LockReason::Trouble);
        } else {
            m_lockAnswers.push_back([answer](bool) { answer(false); });
            startLocking();
        }
        return;
    }

    auto native = std::make_unique<BrowsingContext::Native>();
    native->context = context;
    native->pages = &m_pages;
    native->activity = [self = QPointer(this), opening = m_opening] {
        if (self && self->m_opening == opening)
            self->noteActivity();
    };
    native->pageChange = [self = QPointer(this), opening = m_opening] {
        if (self && self->m_opening == opening)
            self->saveCookiesSoon();
    };
    native->damageAsked = [self = QPointer(this), opening = m_opening](
                                  const QUrl &site, const std::function<void(bool)> &answer) {
        const CefRefPtr<AlloyProfile> open =
                self && self->m_opening == opening ? self->unlocked() : nullptr;
        if (!open
            || !open->GetSiteRecordDetails(site.toEncoded().toStdString(), new DamageReply(answer)))
            answer(false);
    };
    // Before any page can be opened.
    native->sites = sites;
    sites->setLists(stored->sites);
    native->startPage->setSaved(stored->startPage.toUtf8());
    m_context = new BrowsingContext(std::move(native), this);
    m_phase = Phase::Open;
    emit contextChanged();
    answer(true);
}

void EncryptedProfile::answerLater(const Answer &answer, bool ok)
{
    QMetaObject::invokeMethod(this, [answer, ok] { answer(ok); }, Qt::QueuedConnection);
}

void EncryptedProfile::startLocking()
{
    m_phase = Phase::Locking;
    ++m_flushGeneration;
    m_flushStarted = false;
    m_flushDone = false;
    m_hadContext = m_context != nullptr;
    m_flushContext = m_gracefulLock && m_context ? m_context->native().context : nullptr;
    if (m_cancelled)
        *m_cancelled = true;
    if (!m_gracefulLock)
        retireRecordIntents();
    dropContext();
    if (m_gracefulLock)
        m_pages.closeNow();
    tryLock();
}

void EncryptedProfile::tryLock()
{
    if (m_phase != Phase::Locking)
        return;
    if (m_gracefulLock) {
        if (m_working || !m_pages.isEmpty() || m_recordIntents != 0)
            return;
        if (!m_flushDone) {
            if (m_flushStarted)
                return;
            m_flushStarted = true;
            const auto completed = [self = QPointer(this), generation = m_flushGeneration] {
                if (self)
                    self->finishFlushing(generation);
            };
            // Pre-flush only mitigates late cookie loss. Its callback is an
            // event to await, never a durability barrier or a lock acknowledgement.
            if (m_hadContext && m_alloy.flushCookies
                && m_alloy.flushCookies(m_flushContext, completed))
                return;
            // A refused/unavailable flush queued no callback. Do not wait for
            // a nonexistent event or call it a successful flush.
            completed();
            return;
        }
    }
    const int thisTry = ++m_try;
    if (!m_profile) {
        // Without a worker there is nothing that could be open.
        if (!m_working)
            finishLocking();
        return;
    }
    // While a worker unlocks the profile, this only makes it stop sooner. The answer
    // that counts is the one to the try after it is done.
    const bool isAccepted = m_profile->LockAsync(
            new LockReply([self = QPointer(this), thisTry](alloy_site_settings_result_t result) {
                if (self && self->m_try == thisTry)
                    self->finishTry(result);
            }));
    if (!isAccepted)
        retryLock();
}

void EncryptedProfile::finishFlushing(quint64 generation)
{
    if (m_phase != Phase::Locking || !m_gracefulLock || generation != m_flushGeneration
        || m_flushDone)
        return;
    m_flushDone = true;
    m_flushContext = nullptr;
    tryLock();
}

void EncryptedProfile::cancelGracefulLock()
{
    m_gracefulLock = false;
    ++m_flushGeneration;
    m_flushContext = nullptr;
    retireRecordIntents();
}

void EncryptedProfile::retryLock()
{
    // finishOpening() goes on when the worker is done.
    if (!m_working)
        m_retry.start(m_times.lockRetry);
}

void EncryptedProfile::finishTry(alloy_site_settings_result_t result)
{
    if (m_phase != Phase::Locking)
        return;
    if (isLoss(result))
        emit changesLost();
    if (!m_working && result == ALLOY_SETTINGS_OK && m_profile->GetState() == ALLOY_PROFILE_LOCKED)
        finishLocking();
    else
        retryLock();
}

void EncryptedProfile::finishLocking()
{
    m_phase = Phase::Locked;
    giveLockAnswers(true);
    emit locked();
    if (std::exchange(m_saidFailed, false))
        emit lockedByItself(LockReason::None);
}

void EncryptedProfile::giveLockAnswers(bool ok)
{
    m_patience.stop();
    for (const Answer &answer : std::exchange(m_lockAnswers, {}))
        answerLater(answer, ok);
}

// Alloy also tells about the locks we asked for.
void EncryptedProfile::onLocked(alloy_profile_lock_reason_t reason,
                                alloy_site_settings_result_t result)
{
    // A native safety lock can overtake any pending request, including the
    // native request after pre-flush. Its acknowledgement and reason count.
    if (m_phase == Phase::Locking && reason != ALLOY_LOCK_EXPLICIT) {
        cancelGracefulLock();
        if (isLoss(result))
            emit changesLost();
        if (!m_working && result == ALLOY_SETTINGS_OK
            && m_profile->GetState() == ALLOY_PROFILE_LOCKED) {
            // The actual safety reason below supplies the late acknowledgement.
            m_saidFailed = false;
            finishLocking();
        } else {
            tryLock();
        }
        emit lockedByItself(toLockReason(reason));
        return;
    }
    if (m_phase != Phase::Open && m_phase != Phase::Opening)
        return;
    if (m_cancelled)
        *m_cancelled = true;
    if (isLoss(result))
        emit changesLost();
    cancelGracefulLock();
    m_phase = Phase::Locking;
    dropContext();
    if (!m_working && result == ALLOY_SETTINGS_OK && m_profile->GetState() == ALLOY_PROFILE_LOCKED)
        finishLocking();
    else
        tryLock();
    emit lockedByItself(toLockReason(reason));
}

void EncryptedProfile::dropContext()
{
    if (!m_context)
        return;
    // Page views let go of it when it is deleted. One of them can be telling us
    // something right now.
    m_context->close();
    m_context->deleteLater();
    m_context = nullptr;
    emit contextChanged();
}

int systemLockReasons(const AutoLock &autoLock)
{
    return autoLock.withComputer
            ? (1 << ALLOY_LOCK_SLEEP) | (1 << ALLOY_LOCK_SCREEN) | (1 << ALLOY_LOCK_USER_SWITCH)
            : 0;
}

bool EncryptedProfile::applyAutoLock(const AutoLock &autoLock)
{
    using std::chrono::milliseconds;
    const milliseconds idle =
            m_times.idle ? *m_times.idle : toMilliseconds(autoLock.time).value_or(milliseconds(0));
    return m_profile->SetSystemLockReasons(systemLockReasons(autoLock))
            && m_profile->SetAutoLock(idle.count(), m_handler);
}

} // namespace wakaba
