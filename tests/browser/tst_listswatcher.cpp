// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "listswatcher.h"

#include <QTest>
#include <QStringList>

#include <map>
#include <tuple>

using namespace wakaba;
using namespace Qt::StringLiterals;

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

} // namespace

Q_DECLARE_METATYPE(alloy_data_provider_t)
Q_DECLARE_METATYPE(alloy_data_readiness_state_t)

class TestListsWatcher : public QObject
{
    Q_OBJECT

private slots:
    void observesBeforeItsInitialReadAndUsesSnapshots()
    {
        const auto lists = CefRefPtr<FakeLists>(new FakeLists);
        for (const auto provider :
             {ALLOY_DATA_PROVIDER_ADBLOCK_DEFAULT_RESOURCES,
              ALLOY_DATA_PROVIDER_ADBLOCK_FILTER_CATALOG, ALLOY_DATA_PROVIDER_ADBLOCK_FILTERS,
              ALLOY_DATA_PROVIDER_LOCAL_DATA_FILES})
            lists->states[provider] = ALLOY_DATA_LOADING;
        CefRefPtr<AlloyDataReadinessObserver> observer;
        QStringList events;
        ListsReadiness access;
        access.blockAll = [](auto) { return true; };
        access.observe = [&](auto, CefRefPtr<AlloyDataReadinessObserver> next) {
            events << (next ? u"observe"_s : u"clear"_s);
            observer = next;
            return true;
        };
        access.read = [&](auto) -> CefRefPtr<AlloyDataReadiness> {
            events << u"read"_s;
            return lists;
        };
        int changes = 0;
        {
            ListsWatcher watcher(nullptr, [&] { ++changes; }, access);
            QCOMPARE(events, QStringList({u"observe"_s, u"read"_s}));
            QCOMPARE(changes, 0);
            for (auto &[provider, state] : lists->states)
                state = ALLOY_DATA_READY;
            observer->OnDataReadinessChanged(lists);
            QCOMPARE(changes, 1);
            QVERIFY(!watcher.failed());
            observer->OnDataReadinessChanged(lists);
            QCOMPARE(changes, 1);
            lists->states[ALLOY_DATA_PROVIDER_LOCAL_DATA_FILES] = ALLOY_DATA_FAILED;
            observer->OnDataReadinessChanged(lists);
            QVERIFY(watcher.failed());
            QCOMPARE(changes, 2);
            // No timer or repeated query is needed for either transition.
            QCOMPARE(events, QStringList({u"observe"_s, u"read"_s}));
        }
        QCOMPARE(events, QStringList({u"observe"_s, u"read"_s, u"clear"_s}));
    }

    void retiresCallbacksBeforeClearingAndAfterDestruction()
    {
        const auto lists = CefRefPtr<FakeLists>(new FakeLists);
        CefRefPtr<AlloyDataReadinessObserver> retained;
        int changes = 0, clears = 0;
        ListsReadiness access;
        access.blockAll = [](auto) { return true; };
        access.read = [&](auto) -> CefRefPtr<AlloyDataReadiness> { return lists; };
        access.observe = [&](auto, CefRefPtr<AlloyDataReadinessObserver> observer) {
            if (observer) {
                retained = observer;
            } else {
                ++clears;
                // An already-running clear callback must not reach the dying owner.
                retained->OnDataReadinessChanged(lists);
            }
            return true;
        };
        {
            ListsWatcher watcher(nullptr, [&] { ++changes; }, access);
            QVERIFY(watcher.failed());
            QCOMPARE(changes, 1);
        }
        QCOMPARE(clears, 1);
        retained->OnDataReadinessChanged(lists);
        QCOMPARE(changes, 1);
    }

    // The lists may be fine, but ads that they name would be shown. The kid is told.
    void refusedBlockingCountsAsFailed_data()
    {
        QTest::addColumn<bool>("works");
        QTest::newRow("works") << true;
        QTest::newRow("refused") << false;
    }
    void refusedBlockingCountsAsFailed()
    {
        QFETCH(bool, works);
        const auto lists = CefRefPtr<FakeLists>(new FakeLists);
        for (const auto provider :
             {ALLOY_DATA_PROVIDER_ADBLOCK_DEFAULT_RESOURCES,
              ALLOY_DATA_PROVIDER_ADBLOCK_FILTER_CATALOG, ALLOY_DATA_PROVIDER_ADBLOCK_FILTERS,
              ALLOY_DATA_PROVIDER_LOCAL_DATA_FILES})
            lists->states[provider] = ALLOY_DATA_READY;
        QStringList calls;
        ListsReadiness access;
        access.blockAll = [&](auto) {
            calls << u"block"_s;
            return works;
        };
        access.observe = [](auto, auto) { return true; };
        access.read = [&](auto) -> CefRefPtr<AlloyDataReadiness> {
            calls << u"read"_s;
            return lists;
        };
        ListsWatcher watcher(nullptr, [] { }, access);
        QCOMPARE(watcher.failed(), !works);
        QCOMPARE(calls, QStringList({u"block"_s, u"read"_s}));
    }

    void refusedBindingDoesNotClearSomebodyElsesObserver()
    {
        int bindings = 0, clears = 0;
        ListsReadiness access;
        access.blockAll = [](auto) { return true; };
        access.read = [](auto) -> CefRefPtr<AlloyDataReadiness> { return nullptr; };
        access.observe = [&](auto, CefRefPtr<AlloyDataReadinessObserver> observer) {
            observer ? ++bindings : ++clears;
            return false;
        };
        {
            ListsWatcher watcher(nullptr, [] { }, access);
        }
        QCOMPARE(bindings, 1);
        QCOMPARE(clears, 0);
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
