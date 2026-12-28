// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "encryptedprofile.h"

#include "contexts_p.h"
#include "profilepreferences.h"

#include "include/alloy/alloy_request_context.h"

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
    calls.makeContext = [](CefRefPtr<AlloyProfile> profile, ContextReady ready) {
        if (!AlloyCreateEncryptedRequestContext(profile, nullptr, new ContextReply(ready)))
            ready(false, nullptr);
    };
    return calls;
}

class EncryptedProfile::LockHandler : public AlloyProfileLockHandler
{
public:
    explicit LockHandler(EncryptedProfile *owner) : m_owner(owner) { }

    // Alloy can keep the handler longer than its owner exists.
    void release() { m_owner = nullptr; }

    void OnLocked(alloy_profile_lock_reason_t reason, alloy_site_settings_result_t result) override
    {
        if (m_owner)
            m_owner->onLocked(reason, result);
    }

    void OnLockTriggersChanged(int) override { }

private:
    EncryptedProfile *m_owner;

    IMPLEMENT_REFCOUNTING(LockHandler);
};

EncryptedProfile::EncryptedProfile(QString folder, AlloyCalls alloy, ProfileTimes times,
                                   QThreadPool &workers, QObject *parent)
    : QObject(parent),
      m_folder(std::move(folder)),
      m_alloy(std::move(alloy)),
      m_times(times),
      m_workers(workers),
      m_handler(new LockHandler(this))
{
    m_patience.setSingleShot(true);
    connect(&m_patience, &QTimer::timeout, this, [this] {
        m_saidFailed = true;
        giveLockAnswers(false);
    });
    connect(&m_pages, &OpenPages::allClosed, this, &EncryptedProfile::pagesClosed);
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &EncryptedProfile::tryLock);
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

void EncryptedProfile::lock(Answer answer)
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
    if (m_phase != Phase::Locking)
        startLocking();
    else if (!isAsked)
        tryLock();
}

CefRefPtr<AlloyProfile> EncryptedProfile::unlocked() const
{
    return m_phase == Phase::Open ? m_profile : nullptr;
}

std::optional<ProfileSettings> EncryptedProfile::settings() const
{
    if (!m_context || !m_context->isReady())
        return std::nullopt;
    return profilepreferences::read(m_context->native().context);
}

bool EncryptedProfile::setSettings(const ProfileSettings &settings)
{
    if (!m_context || !m_context->isReady()
        || !profilepreferences::write(m_context->native().context, settings)) {
        return false;
    }
    applyAutoLock(settings.autoLock);
    return true;
}

void EncryptedProfile::noteActivity()
{
    if (m_phase == Phase::Open)
        m_profile->NotifyUserActivity();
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

void EncryptedProfile::startOpening(bool creating, std::function<Opened()> work, Answer answer)
{
    m_phase = Phase::Opening;
    ++m_opening;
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

    // Until the profile's own setting can be read.
    applyAutoLock({});
    m_alloy.makeContext(m_profile,
                        [self = QPointer(this), opening = m_opening, creating,
                         answer](bool ok, CefRefPtr<CefRequestContext> context) {
                            if (self)
                                self->finishContext(opening, creating, context, ok, answer);
                        });
}

void EncryptedProfile::finishContext(int opening, bool creating,
                                     CefRefPtr<CefRequestContext> context, bool ok,
                                     const Answer &answer)
{
    if (m_phase != Phase::Opening || m_opening != opening) {
        // Locked in the meantime.
        answer(creating);
        return;
    }
    if (!ok || m_profile->GetState() != ALLOY_PROFILE_UNLOCKED) {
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
    native->activity = [this] { noteActivity(); };
    m_context = new BrowsingContext(std::move(native), this);
    m_phase = Phase::Open;
    if (const std::optional<ProfileSettings> stored = settings())
        applyAutoLock(stored->autoLock);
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
    if (m_cancelled)
        *m_cancelled = true;
    dropContext();
    tryLock();
}

void EncryptedProfile::tryLock()
{
    if (m_phase != Phase::Locking)
        return;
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
    // While opening, making the context fails and says it.
    if (m_phase != Phase::Open)
        return;
    if (isLoss(result))
        emit changesLost();
    m_phase = Phase::Locking;
    dropContext();
    if (result == ALLOY_SETTINGS_OK && m_profile->GetState() == ALLOY_PROFILE_LOCKED)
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

void EncryptedProfile::applyAutoLock(const AutoLock &autoLock)
{
    using std::chrono::milliseconds;
    const milliseconds idle =
            m_times.idle ? *m_times.idle : toMilliseconds(autoLock.time).value_or(milliseconds(0));
    m_profile->SetSystemLockReasons(systemLockReasons(autoLock));
    m_profile->SetAutoLock(idle.count(), m_handler);
}

} // namespace wakaba
