// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "alloyprofilebackend.h"

#include "encryptedprofile.h"
#include "idtext.h"
#include "siteaddress.h"

#include <QEventLoop>
#include <QFileInfo>
#include <QHash>
#include <QPointer>
#include <QThreadPool>
#include <QTimer>

#include <algorithm>
#include <utility>

namespace wakaba {

namespace {

// Locking closes the pages that are left.
constexpr auto closingPatience = std::chrono::seconds(3);
// Alloy locks what is left when it shuts down, so this only keeps the program from
// staying for ever.
constexpr auto lockingPatience = std::chrono::seconds(20);

// While Alloy forgets a site it doesn't tell what others hold, and while it forgets all of
// them it doesn't list them either. Both take a moment.
constexpr int recordTries = 40;
constexpr auto recordRetry = std::chrono::milliseconds(50);

class RecordsReply : public AlloySiteRecordsCallback
{
public:
    explicit RecordsReply(SiteRecords::Listed listed) : m_listed(std::move(listed)) { }

    void OnComplete(alloy_site_settings_result_t result,
                    const std::vector<CefRefPtr<AlloySiteRecord>> &records) override
    {
        if (result != ALLOY_SETTINGS_OK) {
            m_listed(std::nullopt);
            return;
        }
        QList<SiteRecord> list;
        for (const auto &record : records) {
            SiteRecord item{QString::fromStdString(record->GetDomain().ToString()), {}};
            if (const int64_t visit = record->GetLastVisit(); visit > 0)
                item.lastVisit = QDateTime::fromMSecsSinceEpoch(visit / 1000);
            list.append(item);
        }
        m_listed(list);
    }

private:
    const SiteRecords::Listed m_listed;

    IMPLEMENT_REFCOUNTING(RecordsReply);
};

class RecordSummaryReply : public AlloySiteRecordDetailsCallback
{
public:
    using Answer = std::function<void(alloy_site_settings_result_t,
                                      const std::optional<SiteRecordDetails> &)>;
    explicit RecordSummaryReply(Answer answer) : m_answer(std::move(answer)) { }

    void OnComplete(alloy_site_settings_result_t result,
                    CefRefPtr<AlloySiteRecordDetails> details) override
    {
        std::optional<SiteRecordDetails> copied;
        if (result == ALLOY_SETTINGS_OK && details) {
            copied = SiteRecordDetails{details->GetStoredSize(), details->GetStoredCookieCount(),
                                       details->GetSessionCookieCount()};
        }
        m_answer(result, copied);
    }

private:
    const Answer m_answer;
    IMPLEMENT_REFCOUNTING(RecordSummaryReply);
};

class DeletionReply : public AlloyRecordDeletionCallback
{
public:
    using Answer = std::function<void(alloy_site_settings_result_t)>;

    explicit DeletionReply(Answer answer) : m_answer(std::move(answer)) { }

    // Pending files have lost their key. Alloy deletes them at the next unlock.
    void OnComplete(alloy_site_settings_result_t result, bool) override { m_answer(result); }

private:
    const Answer m_answer;

    IMPLEMENT_REFCOUNTING(DeletionReply);
};

class AdmissionReply : public AlloySiteRecordsCallback
{
public:
    explicit AdmissionReply(DeletionReply::Answer answer) : m_answer(std::move(answer)) { }

    void OnComplete(alloy_site_settings_result_t result,
                    const std::vector<CefRefPtr<AlloySiteRecord>> &) override
    {
        m_answer(result);
    }

private:
    const DeletionReply::Answer m_answer;
    IMPLEMENT_REFCOUNTING(AdmissionReply);
};

class DetailsReply : public AlloySiteRecordDetailsCallback
{
public:
    using Answer = std::function<void(alloy_site_settings_result_t, bool)>;
    explicit DetailsReply(Answer answer) : m_answer(std::move(answer)) { }

    void OnComplete(alloy_site_settings_result_t result,
                    CefRefPtr<AlloySiteRecordDetails> details) override
    {
        // What a damaged site has stored can't be read. The site is there all the same, and
        // forgetting it is the only thing that helps.
        const bool isDamaged = result == ALLOY_SETTINGS_INTEGRITY;
        m_answer(isDamaged ? ALLOY_SETTINGS_OK : result, isDamaged || details);
    }

private:
    const Answer m_answer;
    IMPLEMENT_REFCOUNTING(DetailsReply);
};

bool transientAdmission(alloy_site_settings_result_t result)
{
    return result == ALLOY_SETTINGS_CANCELLED || result == ALLOY_SETTINGS_CONFLICT;
}

// One request belongs to one unlock, not just a profile ID. When Alloy forgets the same
// site or all of them, it cancels the requests that wait, and they have to be made again.
class RecordDeletion : public QObject
{
public:
    RecordDeletion(CefRefPtr<AlloyProfile> profile, QString address, bool all,
                   std::function<bool()> current, SiteRecords::Forgotten answer, QObject *parent)
        : QObject(parent),
          m_profile(profile),
          m_address(std::move(address)),
          m_all(all),
          m_current(std::move(current)),
          m_answer(std::move(answer))
    {
        m_retry.setSingleShot(true);
        connect(&m_retry, &QTimer::timeout, this, &RecordDeletion::advance);
    }

    ~RecordDeletion() override
    {
        if (m_answer)
            std::exchange(m_answer, {})(false);
    }

    void checkGeneration()
    {
        if (!m_current())
            finish(false);
    }

    void cancel() { finish(false); }

    void advance()
    {
        if (!m_answer)
            return;
        if (!m_current()) {
            finish(false);
            return;
        }
        const auto deleted = [self = QPointer(this)](alloy_site_settings_result_t result) {
            if (self)
                self->completed(result);
        };
        const auto admitted = [self = QPointer(this)](alloy_site_settings_result_t result,
                                                      bool present) {
            if (self)
                self->admitted(result, present);
        };
        bool accepted;
        if (m_waiting && m_all) {
            accepted = m_profile->ListSiteRecords(
                    new AdmissionReply([admitted](auto result) { admitted(result, true); }));
        } else if (m_waiting) {
            accepted = m_profile->GetSiteRecordDetails(m_address.toStdString(),
                                                       new DetailsReply(admitted));
        } else if (m_all) {
            accepted = m_profile->DeleteAllSiteRecords(new DeletionReply(deleted));
        } else {
            accepted = m_profile->DeleteSiteRecord(m_address.toStdString(),
                                                   new DeletionReply(deleted));
        }
        if (!accepted && m_answer)
            waitForAdmission();
    }

private:
    void admitted(alloy_site_settings_result_t result, bool present)
    {
        if (!m_answer)
            return;
        if (!m_current()) {
            finish(false);
        } else if (result == ALLOY_SETTINGS_OK) {
            // An absent single record is already gone, including the prior
            // retirement barrier. Asking the SDK to delete it returns IO.
            if (!m_all && !present) {
                finish(true);
                return;
            }
            // Leave this callback before submitting: delete-all releases its
            // fence after publishing its completion, in another queue turn.
            m_waiting = false;
            m_retry.start(0);
        } else if (transientAdmission(result)) {
            waitForAdmission();
        } else {
            finish(false);
        }
    }

    void completed(alloy_site_settings_result_t result)
    {
        if (!m_answer)
            return;
        if (!m_current()) {
            finish(false);
        } else if (result == ALLOY_SETTINGS_OK) {
            finish(true);
        } else if (transientAdmission(result)) {
            waitForAdmission();
        } else {
            finish(false);
        }
    }

    void waitForAdmission()
    {
        if (!m_current()) {
            finish(false);
            return;
        }
        m_waiting = true;
        m_retry.start(recordRetry);
    }

    void finish(bool ok)
    {
        m_retry.stop();
        auto answer = std::exchange(m_answer, {});
        deleteLater();
        if (answer)
            answer(ok);
    }

    const CefRefPtr<AlloyProfile> m_profile;
    const QString m_address;
    const bool m_all;
    const std::function<bool()> m_current;
    SiteRecords::Forgotten m_answer;
    QTimer m_retry;
    bool m_waiting = true;
};

} // namespace

struct AlloyProfileBackend::Private
{
    Private(const AlloyCalls &calls, const ProfileTimes &changedTimes)
        : alloy(calls), times(changedTimes)
    {
    }

    CefRefPtr<AlloyProfile> unlocked(const QUuid &id) const
    {
        const EncryptedProfile *profile = profiles.value(id);
        return profile ? profile->unlocked() : nullptr;
    }

    // Runs an event loop until condition is true for every profile. It can only become
    // true together with the signal.
    void waitUntilAll(void (EncryptedProfile::*signal)(),
                      const std::function<bool(const EncryptedProfile *)> &condition,
                      std::chrono::milliseconds patience) const
    {
        const auto isDone = [&] {
            return std::all_of(profiles.begin(), profiles.end(), condition);
        };
        if (isDone())
            return;
        QEventLoop loop;
        for (EncryptedProfile *profile : profiles) {
            QObject::connect(profile, signal, &loop, [&] {
                if (isDone())
                    loop.quit();
            });
        }
        QTimer::singleShot(patience, &loop, &QEventLoop::quit);
        loop.exec();
    }

    const AlloyCalls alloy;
    const ProfileTimes times;
    QThreadPool workers;
    QHash<QUuid, EncryptedProfile *> profiles;
    bool started = false;
    std::vector<std::function<void()>> waiting;
};

AlloyProfileBackend::AlloyProfileBackend(QObject *parent)
    : AlloyProfileBackend(AlloyCalls::real(), ProfileTimes(), parent)
{
}

AlloyProfileBackend::AlloyProfileBackend(const AlloyCalls &alloy, const ProfileTimes &times,
                                         QObject *parent)
    : QObject(parent), d(std::make_unique<Private>(alloy, times))
{
    // Turning a password into a key takes 64 MB each time.
    d->workers.setMaxThreadCount(2);
}

AlloyProfileBackend::~AlloyProfileBackend()
{
    d->started = false;
    cancelDeletions();
    d->workers.waitForDone();
    qDeleteAll(d->profiles);
}

void AlloyProfileBackend::start()
{
    d->started = true;
    for (const auto &request : std::exchange(d->waiting, {}))
        request();
}

void AlloyProfileBackend::finish()
{
    d->started = false;
    cancelDeletions();
    d->waiting.clear();
    d->waitUntilAll(
            &EncryptedProfile::pagesClosed,
            [](const EncryptedProfile *profile) { return !profile->hasPages(); }, closingPatience);
    for (EncryptedProfile *profile : std::as_const(d->profiles))
        profile->lock([](bool) { });
    d->waitUntilAll(
            &EncryptedProfile::locked,
            [](const EncryptedProfile *profile) { return profile->isLocked(); }, lockingPatience);
    for (EncryptedProfile *profile : std::as_const(d->profiles)) {
        if (profile->isLocked())
            profile->release();
    }
    d->workers.waitForDone();
}

void AlloyProfileBackend::create(const QString &folder, Password password, Answer answer)
{
    whenStarted([this, folder, answer = std::move(answer),
                 kept = std::make_shared<Password>(std::move(password))] {
        if (EncryptedProfile *profile = profileIn(folder))
            profile->create(std::move(*kept), answer);
        else
            QMetaObject::invokeMethod(this, [answer] { answer(false); }, Qt::QueuedConnection);
    });
}

void AlloyProfileBackend::unlock(const QString &folder, Password password, Answer answer)
{
    whenStarted([this, folder, answer = std::move(answer),
                 kept = std::make_shared<Password>(std::move(password))] {
        if (EncryptedProfile *profile = profileIn(folder))
            profile->unlock(std::move(*kept), answer);
        else
            QMetaObject::invokeMethod(this, [answer] { answer(false); }, Qt::QueuedConnection);
    });
}

void AlloyProfileBackend::lock(const QString &folder, Answer answer)
{
    whenStarted([this, folder, answer = std::move(answer)] {
        // What this backend never opened is locked.
        if (EncryptedProfile *profile = profileIn(folder))
            profile->lock(answer);
        else
            QMetaObject::invokeMethod(this, [answer] { answer(true); }, Qt::QueuedConnection);
    });
}

void AlloyProfileBackend::lockGracefully(const QString &folder, Answer answer)
{
    whenStarted([this, folder, answer = std::move(answer)] {
        if (EncryptedProfile *profile = profileIn(folder))
            profile->lockGracefully(answer);
        else
            QMetaObject::invokeMethod(this, [answer] { answer(true); }, Qt::QueuedConnection);
    });
}

bool AlloyProfileBackend::canChangePassword() const
{
    return bool(d->alloy.changePassword);
}

void AlloyProfileBackend::changePassword(const QString &folder, Password current, Password next,
                                         PasswordAnswer answer)
{
    whenStarted([this, folder, answer = std::move(answer),
                 current = std::make_shared<Password>(std::move(current)),
                 next = std::make_shared<Password>(std::move(next))] {
        if (EncryptedProfile *profile = profileIn(folder))
            profile->changePassword(std::move(*current), std::move(*next), answer);
        else
            QMetaObject::invokeMethod(
                    this, [answer] { answer(PasswordChange::Failed); }, Qt::QueuedConnection);
    });
}

void AlloyProfileBackend::remove(const QString &folder, Answer answer)
{
    whenStarted([this, folder, answer = std::move(answer)] {
        EncryptedProfile *profile = profileIn(folder);
        if (!profile) {
            QMetaObject::invokeMethod(this, [answer] { answer(false); }, Qt::QueuedConnection);
            return;
        }
        const QUuid id = d->profiles.key(profile);
        profile->remove([this, id, profile, answer](bool ok) {
            // Nothing is left of it here, either.
            if (ok && d->profiles.value(id) == profile) {
                d->profiles.remove(id);
                profile->deleteLater();
            }
            answer(ok);
        });
    });
}

void AlloyProfileBackend::saveCookies()
{
    for (EncryptedProfile *profile : std::as_const(d->profiles))
        profile->saveCookies();
}

BrowsingContext *AlloyProfileBackend::context(const QUuid &profile) const
{
    const EncryptedProfile *found = d->profiles.value(profile);
    return found ? found->context() : nullptr;
}

std::optional<ProfileSettings> AlloyProfileBackend::settings(const QUuid &profile) const
{
    const EncryptedProfile *found = d->profiles.value(profile);
    return found ? found->settings() : std::nullopt;
}

bool AlloyProfileBackend::setSettings(const QUuid &profile, const ProfileSettings &settings)
{
    EncryptedProfile *found = d->profiles.value(profile);
    return found && found->setSettings(settings);
}

void AlloyProfileBackend::list(const QUuid &profile, Listed listed)
{
    askForRecords(profile, listed, recordTries, recordGeneration(profile));
}

std::function<bool()> AlloyProfileBackend::recordGeneration(const QUuid &profile) const
{
    const CefRefPtr<AlloyProfile> unlocked = d->unlocked(profile);
    const QPointer<BrowsingContext> original = context(profile);
    return [self = QPointer(this), profile, unlocked, original] {
        return self && self->d->started && original && self->context(profile) == original
                && self->d->unlocked(profile) == unlocked
                && unlocked->GetState() == ALLOY_PROFILE_UNLOCKED;
    };
}

void AlloyProfileBackend::askForRecords(const QUuid &profile, const Listed &listed, int triesLeft,
                                        const std::function<bool()> &current)
{
    const auto reply = [self = QPointer(this), profile, listed, current,
                        triesLeft](const std::optional<QList<SiteRecord>> &records) {
        if (!current()) {
            listed(std::nullopt);
            return;
        }
        if (records || !self || triesLeft <= 1) {
            listed(records);
            return;
        }
        QTimer::singleShot(recordRetry, self, [self, profile, listed, triesLeft, current] {
            self->askForRecords(profile, listed, triesLeft - 1, current);
        });
    };
    const CefRefPtr<AlloyProfile> unlocked = current() ? d->unlocked(profile) : nullptr;
    if (!unlocked || !unlocked->ListSiteRecords(new RecordsReply(reply)))
        QMetaObject::invokeMethod(this, [listed] { listed(std::nullopt); }, Qt::QueuedConnection);
}

void AlloyProfileBackend::details(const QUuid &profile, const QString &site, Detailed detailed)
{
    askForDetails(profile, site, detailed, recordTries, recordGeneration(profile));
}

std::chrono::seconds AlloyProfileBackend::memoryTime() const
{
    return d->times.siteMemory;
}

void AlloyProfileBackend::askForDetails(const QUuid &profile, const QString &site,
                                        const Detailed &detailed, int triesLeft,
                                        const std::function<bool()> &current)
{
    const auto reply = [self = QPointer(this), profile, site, detailed, triesLeft,
                        current](alloy_site_settings_result_t result,
                                 const std::optional<SiteRecordDetails> &details) {
        if (!current()) {
            detailed(std::nullopt);
        } else if (self && triesLeft > 1
                   && (result == ALLOY_SETTINGS_CANCELLED || result == ALLOY_SETTINGS_CONFLICT)) {
            QTimer::singleShot(recordRetry, self, [=] {
                self->askForDetails(profile, site, detailed, triesLeft - 1, current);
            });
        } else {
            detailed(details);
        }
    };
    const CefRefPtr<AlloyProfile> unlocked = current() ? d->unlocked(profile) : nullptr;
    if (!unlocked
        || !unlocked->GetSiteRecordDetails(addressOfSite(site).toStdString(),
                                           new RecordSummaryReply(reply)))
        QMetaObject::invokeMethod(
                this, [detailed] { detailed(std::nullopt); }, Qt::QueuedConnection);
}

void AlloyProfileBackend::forget(const QUuid &profile, const QString &site, Forgotten forgotten)
{
    startDeletion(profile, addressOfSite(site), false, std::move(forgotten));
}

void AlloyProfileBackend::forgetAll(const QUuid &profile, Forgotten forgotten)
{
    startDeletion(profile, {}, true, std::move(forgotten));
}

void AlloyProfileBackend::startDeletion(const QUuid &profile, const QString &address, bool all,
                                        Forgotten forgotten)
{
    const CefRefPtr<AlloyProfile> unlocked = d->unlocked(profile);
    const QPointer<BrowsingContext> original = context(profile);
    const QPointer<EncryptedProfile> owner = d->profiles.value(profile);
    const auto generation =
            unlocked && original && d->started && owner ? owner->beginRecordIntent() : std::nullopt;
    if (!generation) {
        QMetaObject::invokeMethod(this, [forgotten] { forgotten(false); }, Qt::QueuedConnection);
        return;
    }
    const auto current = [self = QPointer(this), owner, generation = *generation] {
        return self && self->d->started && owner && owner->recordIntentCurrent(generation);
    };
    const auto completed = [owner, generation = *generation,
                            forgotten = std::move(forgotten)](bool ok) {
        // The consumer sees its actual answer before its drain slot is released.
        forgotten(ok);
        if (owner)
            owner->finishRecordIntent(generation);
    };
    auto *request = new RecordDeletion(unlocked, address, all, current, completed, this);
    connect(owner, &EncryptedProfile::recordIntentsRetired, request,
            &RecordDeletion::checkGeneration);
    request->advance();
}

void AlloyProfileBackend::cancelDeletions()
{
    // Settle callers while this backend and its profile state are still alive,
    // not from the QObject base destructor after Private has gone.
    const auto owned = children();
    for (QObject *child : owned) {
        if (auto *request = dynamic_cast<RecordDeletion *>(child))
            request->cancel();
    }
}

// Returns null for a folder that is not named by an id.
EncryptedProfile *AlloyProfileBackend::profileIn(const QString &folder)
{
    const std::optional<QUuid> id = idFromText(QFileInfo(folder).fileName());
    if (!id)
        return nullptr;
    EncryptedProfile *&profile = d->profiles[*id];
    if (!profile) {
        profile = new EncryptedProfile(folder, d->alloy, d->times, d->workers);
        connect(profile, &EncryptedProfile::contextChanged, this,
                [this, id = *id] { emit contextChanged(id); });
        connect(profile, &EncryptedProfile::lockedByItself, this,
                [this, id = *id](ProfileSession::LockReason reason) {
                    emit lockedByItself(id, reason);
                });
        connect(profile, &EncryptedProfile::changesLost, this,
                [this, id = *id] { emit changesLost(id); });
    }
    return profile;
}

void AlloyProfileBackend::whenStarted(std::function<void()> request)
{
    if (d->started)
        request();
    else
        d->waiting.push_back(std::move(request));
}

} // namespace wakaba
