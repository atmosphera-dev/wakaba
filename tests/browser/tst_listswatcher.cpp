// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "listswatcher.h"

#include <QSignalSpy>
#include <QTest>
#include <QTimer>

#include <map>
#include <tuple>

using namespace wakaba;

namespace {

class FakeStatus : public AlloyDataProviderStatus
{
public:
    explicit FakeStatus(alloy_data_readiness_state_t state) : m_state(state) { }

    alloy_data_readiness_state_t GetState() override { return m_state; }
    uint64_t GetGeneration() override { return 1; }
    CefString GetVersion() override { return {}; }

private:
    alloy_data_readiness_state_t m_state;

    IMPLEMENT_REFCOUNTING(FakeStatus);
};

class FakeLists : public AlloyDataReadiness
{
public:
    CefRefPtr<AlloyDataProviderStatus> Get(alloy_data_provider_t provider) override
    {
        const auto it = states.find(provider);
        return it == states.end() ? nullptr : new FakeStatus(it->second);
    }
    void GetDictionaryLanguages(std::vector<CefString> &) override { }
    CefRefPtr<AlloyDataProviderStatus> GetDictionary(const CefString &) override { return nullptr; }

    std::map<alloy_data_provider_t, alloy_data_readiness_state_t> states;

private:
    IMPLEMENT_REFCOUNTING(FakeLists);
};

CefRefPtr<FakeLists> allLists(alloy_data_readiness_state_t state)
{
    const CefRefPtr<FakeLists> lists = new FakeLists;
    for (const auto provider :
         {ALLOY_DATA_PROVIDER_ADBLOCK_DEFAULT_RESOURCES, ALLOY_DATA_PROVIDER_ADBLOCK_FILTER_CATALOG,
          ALLOY_DATA_PROVIDER_ADBLOCK_FILTERS, ALLOY_DATA_PROVIDER_LOCAL_DATA_FILES})
        lists->states[provider] = state;
    return lists;
}

void letTimersRun()
{
    QTimer timer;
    QSignalSpy ticks(&timer, &QTimer::timeout);
    timer.start(50);
    QTRY_VERIFY(ticks.count() >= 2);
}

} // namespace

Q_DECLARE_METATYPE(alloy_data_provider_t)
Q_DECLARE_METATYPE(alloy_data_readiness_state_t)

class TestListsWatcher : public QObject
{
    Q_OBJECT

private slots:
    void permission()
    {
        QVERIFY(!listsAllowBrowsing(ListsState::Loading));
        QVERIFY(listsAllowBrowsing(ListsState::Working));
        QVERIFY(listsAllowBrowsing(ListsState::Failed));
    }

    void snapshotArrivesAfterInitialization()
    {
        const CefRefPtr<FakeLists> lists = new FakeLists;
        for (const auto provider :
             {ALLOY_DATA_PROVIDER_ADBLOCK_DEFAULT_RESOURCES,
              ALLOY_DATA_PROVIDER_ADBLOCK_FILTER_CATALOG, ALLOY_DATA_PROVIDER_ADBLOCK_FILTERS,
              ALLOY_DATA_PROVIDER_LOCAL_DATA_FILES})
            lists->states[provider] = ALLOY_DATA_READY;
        bool published = false;
        int changes = 0;
        ListsWatcher watcher(
                nullptr, [&] { ++changes; },
                [&]() -> CefRefPtr<AlloyDataReadiness> { return published ? lists : nullptr; });
        QCOMPARE(watcher.state(), ListsState::Loading);
        published = true;
        QTRY_COMPARE(watcher.state(), ListsState::Working);
        QCOMPARE(changes, 1);
    }

    void initializerFails()
    {
        int changes = 0;
        ListsWatcher watcher(nullptr, [&] { ++changes; }, [] { return nullptr; });
        watcher.fail();
        QCOMPARE(watcher.state(), ListsState::Failed);
        QCOMPARE(changes, 1);
        watcher.fail();
        QCOMPARE(changes, 1);
    }

    void registrationEndsBeforeReturning()
    {
        bool ownerStarted = false;
        int bindings = 0, unbindings = 0, changes = 0;
        bool bound = false, checkedOnNextTurn = false;
        const auto ready = allLists(ALLOY_DATA_LOADING);
        ListsWatcher watcher(
                nullptr, [&] { ++changes; },
                [&]() -> CefRefPtr<AlloyDataReadiness> { return ownerStarted ? ready : nullptr; },
                [&](CefRefPtr<AlloyDataReadinessObserver> observer) {
                    if (observer) {
                        ownerStarted = true;
                        bound = true;
                        ++bindings;
                        QTimer::singleShot(0, this, [&] {
                            checkedOnNextTurn = true;
                            QVERIFY(!bound);
                        });
                    } else {
                        bound = false;
                        ++unbindings;
                    }
                    return true;
                });
        QCOMPARE(watcher.state(), ListsState::Loading);
        QTRY_VERIFY(checkedOnNextTurn);
        QCOMPARE(bindings, 1);
        QCOMPARE(unbindings, 1);
        QVERIFY(!bound);
        QCOMPARE(changes, 0);
    }

    void pollingCompletesAndIgnoresLateChanges()
    {
        CefRefPtr<AlloyDataReadinessObserver> saved;
        int unbindings = 0, changes = 0, reads = 0;
        auto snapshot = allLists(ALLOY_DATA_LOADING);
        {
            ListsWatcher watcher(
                    nullptr, [&] { ++changes; },
                    [&]() -> CefRefPtr<AlloyDataReadiness> {
                        ++reads;
                        return snapshot;
                    },
                    [&](CefRefPtr<AlloyDataReadinessObserver> observer) {
                        if (observer)
                            saved = observer;
                        else
                            ++unbindings;
                        return true;
                    });
            QCOMPARE(watcher.state(), ListsState::Loading);
            QCOMPARE(unbindings, 1);
            saved->OnDataReadinessChanged(allLists(ALLOY_DATA_READY));
            QCOMPARE(watcher.state(), ListsState::Loading);
            snapshot = allLists(ALLOY_DATA_READY);
            QTRY_COMPARE(watcher.state(), ListsState::Working);
            QCOMPARE(unbindings, 1);
            saved->OnDataReadinessChanged(allLists(ALLOY_DATA_LOADING));
            QCOMPARE(watcher.state(), ListsState::Working);
            QCOMPARE(changes, 1);
            const int finalReads = reads;
            letTimersRun();
            QCOMPARE(reads, finalReads);
        }
        saved->OnDataReadinessChanged(allLists(ALLOY_DATA_FAILED));
        QCOMPARE(changes, 1);
        QCOMPARE(unbindings, 1);
    }

    void closeWhilePolling()
    {
        CefRefPtr<AlloyDataReadinessObserver> saved;
        int unbindings = 0, changes = 0, reads = 0;
        {
            ListsWatcher watcher(
                    nullptr, [&] { ++changes; },
                    [&]() -> CefRefPtr<AlloyDataReadiness> {
                        ++reads;
                        return nullptr;
                    },
                    [&](CefRefPtr<AlloyDataReadinessObserver> observer) {
                        if (observer)
                            saved = observer;
                        else
                            ++unbindings;
                        return true;
                    });
            QCOMPARE(watcher.state(), ListsState::Loading);
            QCOMPARE(unbindings, 1);
        }
        QCOMPARE(unbindings, 1);
        const int finalReads = reads;
        letTimersRun();
        QCOMPARE(reads, finalReads);
        saved->OnDataReadinessChanged(allLists(ALLOY_DATA_READY));
        QCOMPARE(changes, 0);
    }

    void refusedRegistrationIsRetried()
    {
        CefRefPtr<AlloyDataReadinessObserver> saved;
        bool available = false;
        int attempts = 0, unbindings = 0, changes = 0;
        auto snapshot = allLists(ALLOY_DATA_LOADING);
        ListsWatcher watcher(
                nullptr, [&] { ++changes; },
                [&]() -> CefRefPtr<AlloyDataReadiness> { return snapshot; },
                [&](CefRefPtr<AlloyDataReadinessObserver> observer) {
                    if (!observer) {
                        ++unbindings;
                        return true;
                    }
                    ++attempts;
                    if (available)
                        saved = observer;
                    return available;
                });
        QCOMPARE(attempts, 1);
        QCOMPARE(unbindings, 0);
        available = true;
        QTRY_VERIFY(saved);
        QVERIFY(attempts > 1);
        QCOMPARE(unbindings, 1);
        saved->OnDataReadinessChanged(allLists(ALLOY_DATA_FAILED));
        QCOMPARE(watcher.state(), ListsState::Loading);
        snapshot = allLists(ALLOY_DATA_FAILED);
        QTRY_COMPARE(watcher.state(), ListsState::Failed);
        QCOMPARE(changes, 1);
        QCOMPARE(unbindings, 1);
        const int finalAttempts = attempts;
        letTimersRun();
        QCOMPARE(attempts, finalAttempts);
    }

    void state_data()
    {
        QTest::addColumn<alloy_data_provider_t>("provider");
        QTest::addColumn<alloy_data_readiness_state_t>("state");
        QTest::addColumn<ListsState>("expected");

        const std::pair<const char *, alloy_data_provider_t> providers[] = {
                {"resources", ALLOY_DATA_PROVIDER_ADBLOCK_DEFAULT_RESOURCES},
                {"catalog", ALLOY_DATA_PROVIDER_ADBLOCK_FILTER_CATALOG},
                {"filters", ALLOY_DATA_PROVIDER_ADBLOCK_FILTERS},
                {"links", ALLOY_DATA_PROVIDER_LOCAL_DATA_FILES},
        };
        const std::tuple<const char *, alloy_data_readiness_state_t, ListsState> states[] = {
                {"ready", ALLOY_DATA_READY, ListsState::Working},
                {"loading", ALLOY_DATA_LOADING, ListsState::Loading},
                {"failed", ALLOY_DATA_FAILED, ListsState::Failed},
                {"not there", ALLOY_DATA_NOT_CONFIGURED, ListsState::Failed},
                {"no folder", ALLOY_DATA_DIRECTORY_INVALID, ListsState::Failed},
        };
        for (const auto &[what, provider] : providers) {
            for (const auto &[name, state, expected] : states) {
                // The filters of a context that has no page yet.
                const bool isLater = provider == ALLOY_DATA_PROVIDER_ADBLOCK_FILTERS
                        && state == ALLOY_DATA_NOT_CONFIGURED;
                QTest::addRow("%s %s", what, name)
                        << provider << state << (isLater ? ListsState::Loading : expected);
            }
        }
        QTest::newRow("no dictionary") << ALLOY_DATA_PROVIDER_SPELLCHECK_DICTIONARY
                                       << ALLOY_DATA_FAILED << ListsState::Working;
    }

    void state()
    {
        QFETCH(const alloy_data_provider_t, provider);
        QFETCH(const alloy_data_readiness_state_t, state);
        const CefRefPtr<FakeLists> lists = new FakeLists;
        for (const auto each :
             {ALLOY_DATA_PROVIDER_ADBLOCK_DEFAULT_RESOURCES,
              ALLOY_DATA_PROVIDER_ADBLOCK_FILTER_CATALOG, ALLOY_DATA_PROVIDER_ADBLOCK_FILTERS,
              ALLOY_DATA_PROVIDER_LOCAL_DATA_FILES, ALLOY_DATA_PROVIDER_SPELLCHECK_DICTIONARY})
            lists->states[each] = ALLOY_DATA_READY;
        lists->states[provider] = state;
        QTEST(listsState(*lists), "expected");
    }

    // One that failed is enough, whatever the others still do.
    void failedWhileLoading()
    {
        const CefRefPtr<FakeLists> lists = new FakeLists;
        lists->states = {{ALLOY_DATA_PROVIDER_ADBLOCK_DEFAULT_RESOURCES, ALLOY_DATA_LOADING},
                         {ALLOY_DATA_PROVIDER_ADBLOCK_FILTER_CATALOG, ALLOY_DATA_FAILED},
                         {ALLOY_DATA_PROVIDER_ADBLOCK_FILTERS, ALLOY_DATA_LOADING},
                         {ALLOY_DATA_PROVIDER_LOCAL_DATA_FILES, ALLOY_DATA_READY}};
        QCOMPARE(listsState(*lists), ListsState::Failed);
    }

    void noLists()
    {
        const CefRefPtr<FakeLists> lists = new FakeLists;
        for (const auto each :
             {ALLOY_DATA_PROVIDER_ADBLOCK_DEFAULT_RESOURCES,
              ALLOY_DATA_PROVIDER_ADBLOCK_FILTER_CATALOG, ALLOY_DATA_PROVIDER_ADBLOCK_FILTERS,
              ALLOY_DATA_PROVIDER_LOCAL_DATA_FILES, ALLOY_DATA_PROVIDER_SPELLCHECK_DICTIONARY})
            lists->states[each] = ALLOY_DATA_NOT_CONFIGURED;
        QCOMPARE(listsState(*lists), ListsState::Failed);
    }

    void nothingKnown()
    {
        const CefRefPtr<FakeLists> lists = new FakeLists;
        QCOMPARE(listsState(*lists), ListsState::Failed);
    }
};

QTEST_GUILESS_MAIN(TestListsWatcher)

#include "tst_listswatcher.moc"
