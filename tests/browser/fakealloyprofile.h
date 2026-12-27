// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "include/alloy/alloy_profile.h"

#include <QList>
#include <QSemaphore>

#include <atomic>
#include <functional>
#include <vector>

class FakeSiteRecord : public AlloySiteRecord
{
public:
    FakeSiteRecord(const char *site, int64_t lastVisit) : m_site(site), m_lastVisit(lastVisit) { }

    CefString GetDomain() override { return m_site; }
    int64_t GetLastVisit() override { return m_lastVisit; }

private:
    const char *m_site;
    int64_t m_lastVisit;

    IMPLEMENT_REFCOUNTING(FakeSiteRecord);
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
        if (refusedListings > 0) {
            --refusedListings;
            callback->OnComplete(ALLOY_SETTINGS_CONFLICT, {});
        } else {
            callback->OnComplete(ALLOY_SETTINGS_OK, records);
        }
        return true;
    }
    bool DeleteSiteRecord(const CefString &address,
                          CefRefPtr<AlloyRecordDeletionCallback> callback) override
    {
        deleted = address.ToString();
        callback->OnComplete(deletionResult, false);
        return true;
    }
    bool DeleteAllSiteRecords(CefRefPtr<AlloyRecordDeletionCallback>) override { return false; }
    bool GetSiteRecordDetails(const CefString &, CefRefPtr<AlloySiteRecordDetailsCallback>) override
    {
        return false;
    }

    std::atomic<alloy_profile_state_t> state = ALLOY_PROFILE_LOCKED;
    std::atomic<const char16_t *> passwordMemory = nullptr;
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
    int listings = 0;
    int refusedListings = 0;
    std::string deleted;
    Result deletionResult = ALLOY_SETTINGS_OK;

private:
    IMPLEMENT_REFCOUNTING(FakeAlloyProfile);
};
