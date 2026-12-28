// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "listswatcher.h"

#include <QTest>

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

} // namespace

Q_DECLARE_METATYPE(alloy_data_provider_t)
Q_DECLARE_METATYPE(alloy_data_readiness_state_t)

class TestListsWatcher : public QObject
{
    Q_OBJECT

private slots:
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
