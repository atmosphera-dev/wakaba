// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "include/alloy/alloy_profile.h"

#include <QList>
#include <QHash>
#include <QSemaphore>
#include <QUrl>

#include <atomic>
#include <functional>
#include <utility>
#include <vector>

class FakeSiteRecord : public AlloySiteRecord
{
public:
    FakeSiteRecord(const char *site, int64_t lastVisit) : m_site(site), m_lastVisit(lastVisit) { }

    CefString GetDomain() override { return m_site; }
    int64_t GetLastVisit() override { return m_lastVisit; }
    bool IsDamaged() override { return false; }

private:
    const char *m_site;
    int64_t m_lastVisit;

    IMPLEMENT_REFCOUNTING(FakeSiteRecord);
};

class FakeRecordDetails : public AlloySiteRecordDetails
{
public:
    explicit FakeRecordDetails(std::string domain) : m_domain(std::move(domain)) { }
    CefString GetDomain() override { return m_domain; }
    int64_t GetStoredSize() override { return 0; }
    int GetStoredCookieCount() override { return 0; }
    int GetSessionCookieCount() override { return 0; }

private:
    const std::string m_domain;
    IMPLEMENT_REFCOUNTING(FakeRecordDetails);
};

class FakeDetailsFromList : public AlloySiteRecordsCallback
{
public:
    FakeDetailsFromList(QString domain, CefRefPtr<AlloySiteRecordDetailsCallback> callback)
        : m_domain(std::move(domain)), m_callback(callback)
    {
    }
    void OnComplete(alloy_site_settings_result_t result,
                    const std::vector<CefRefPtr<AlloySiteRecord>> &records) override
    {
        CefRefPtr<AlloySiteRecordDetails> details;
        if (result == ALLOY_SETTINGS_OK) {
            for (const auto &record : records) {
                const std::string domain = record->GetDomain().ToString();
                if (QString::fromStdString(domain) == m_domain)
                    details = new FakeRecordDetails(domain);
            }
        }
        m_callback->OnComplete(result, details);
    }

private:
    const QString m_domain;
    const CefRefPtr<AlloySiteRecordDetailsCallback> m_callback;
    IMPLEMENT_REFCOUNTING(FakeDetailsFromList);
};

// Alloy's side of a profile, which does what the test says. unlock() runs in a worker
// thread, everything else in the test's own.
class FakeAlloyProfile : public AlloyProfile
{
public:
    using Result = alloy_site_settings_result_t;

    bool UnlockWithPassword(const CefString &password) override
    {
        passwordMemory = password.c_str();
        ++unlocks;
        unlockStarted.release();
        if (waitsWhileUnlocking)
            mayUnlock.acquire();
        if (unlockWorks)
            state = ALLOY_PROFILE_UNLOCKED;
        return unlockWorks;
    }

    alloy_password_result_t ChangePassword(const CefString &current, const CefString &next) override
    {
        changedFrom = current.ToString();
        changedTo = next.ToString();
        return changeResult;
    }

    // For a lock in a worker.
    bool Lock() override
    {
        state = ALLOY_PROFILE_LOCKED;
        return true;
    }

    bool LockAsync(CefRefPtr<AlloyProfileLockCallback> callback) override
    {
        ++lockTries;
        if (refusedLocks > 0) {
            --refusedLocks;
            return false;
        }
        waitingLocks.push_back(callback);
        return true;
    }

    // Answers every LockAsync() so far.
    void answerLocks(Result result, alloy_profile_state_t newState)
    {
        state = newState;
        std::vector<CefRefPtr<AlloyProfileLockCallback>> waiting;
        waiting.swap(waitingLocks);
        for (const auto &callback : waiting)
            callback->OnComplete(result);
    }

    alloy_profile_state_t GetState() override { return state; }

    bool SetAutoLock(int64_t idle, CefRefPtr<AlloyProfileLockHandler> newHandler) override
    {
        idleTimes.append(idle);
        handler = newHandler;
        return true;
    }

    bool NotifyUserActivity() override
    {
        ++activities;
        return true;
    }

    bool SetSystemLockReasons(int reasons) override
    {
        systemReasons.append(reasons);
        return systemPolicyWorks && reasons != refusedSystemReasons;
    }

    QList<int> systemReasons;
    bool systemPolicyWorks = true;
    int refusedSystemReasons = -1;

    bool SetDecaySettings(int64_t seconds, alloy_decay_timebase_t) override
    {
        if (decayWorks)
            decay = seconds;
        return decayWorks;
    }

    bool GetDecaySettings(int64_t &seconds, int &start) override
    {
        seconds = decay;
        start = ALLOY_DECAY_SINCE_LAST_VISIT;
        return true;
    }

    bool UnlockWithKeySource(CefRefPtr<AlloyKeySource>) override { return false; }
    alloy_keyring_result_t UnlockWithKeyring() override { return ALLOY_KEYRING_FAILED; }
    bool NotifyLockSignal(alloy_profile_lock_reason_t) override { return false; }
    bool GetFirstPartyEmbeds(const CefString &, CefRefPtr<AlloySiteSettingsCallback>) override
    {
        return false;
    }
    bool SetFirstPartyEmbeds(const CefString &, const std::vector<CefString> &,
                             CefRefPtr<AlloySiteSettingsCallback>) override
    {
        return false;
    }
    bool ListSiteRecords(CefRefPtr<AlloySiteRecordsCallback> callback) override
    {
        ++listings;
        if (!acceptListings)
            return false;
        if (holdListings) {
            waitingListings.push_back(callback);
        } else if (refusedListings > 0) {
            --refusedListings;
            callback->OnComplete(ALLOY_SETTINGS_CONFLICT, {});
        } else {
            callback->OnComplete(ALLOY_SETTINGS_OK, records);
        }
        return true;
    }
    void answerListings(Result result)
    {
        auto waiting = std::exchange(waitingListings, {});
        for (const auto &reply : waiting)
            reply->OnComplete(result,
                              result == ALLOY_SETTINGS_OK
                                      ? records
                                      : std::vector<CefRefPtr<AlloySiteRecord>>());
    }

    bool DeleteSiteRecord(const CefString &address,
                          CefRefPtr<AlloyRecordDeletionCallback> callback) override
    {
        deleted = address.ToString();
        return deleteRecords(callback);
    }
    bool DeleteAllSiteRecords(CefRefPtr<AlloyRecordDeletionCallback> callback) override
    {
        ++allDeletions;
        return deleteRecords(callback);
    }
    bool deleteRecords(CefRefPtr<AlloyRecordDeletionCallback> callback)
    {
        ++deletions;
        if (holdListingsAfterDeletion)
            holdListings = true;
        if (!acceptDeletions)
            return false;
        if (holdDeletions)
            waitingDeletions.push_back(callback);
        else
            callback->OnComplete(deletionResult, false);
        return true;
    }
    bool GetSiteRecordDetails(const CefString &address,
                              CefRefPtr<AlloySiteRecordDetailsCallback> callback) override
    {
        const QString host =
                QUrl(QString::fromStdString(address.ToString())).host(QUrl::FullyEncoded);
        return ListSiteRecords(new FakeDetailsFromList(recordDomains.value(host, host), callback));
    }

    std::atomic<alloy_profile_state_t> state = ALLOY_PROFILE_LOCKED;
    std::atomic<const char16_t *> passwordMemory = nullptr;
    std::string changedFrom;
    std::string changedTo;
    alloy_password_result_t changeResult = ALLOY_PASSWORD_CHANGED;
    std::atomic<int> unlocks = 0;
    std::atomic<bool> unlockWorks = true;
    std::atomic<bool> decayWorks = true;
    std::atomic<int64_t> decay = 0;
    QSemaphore unlockStarted;
    QSemaphore mayUnlock;
    bool waitsWhileUnlocking = false;

    int lockTries = 0;
    int refusedLocks = 0;
    std::vector<CefRefPtr<AlloyProfileLockCallback>> waitingLocks;
    QList<qint64> idleTimes;
    CefRefPtr<AlloyProfileLockHandler> handler;
    int activities = 0;
    std::vector<CefRefPtr<AlloySiteRecord>> records;
    QHash<QString, QString> recordDomains;
    int listings = 0;
    int refusedListings = 0;
    bool acceptListings = true;
    bool holdListings = false;
    bool holdListingsAfterDeletion = false;
    std::vector<CefRefPtr<AlloySiteRecordsCallback>> waitingListings;
    std::string deleted;
    int deletions = 0;
    int allDeletions = 0;
    bool acceptDeletions = true;
    bool holdDeletions = false;
    std::vector<CefRefPtr<AlloyRecordDeletionCallback>> waitingDeletions;
    Result deletionResult = ALLOY_SETTINGS_OK;

private:
    IMPLEMENT_REFCOUNTING(FakeAlloyProfile);
};
