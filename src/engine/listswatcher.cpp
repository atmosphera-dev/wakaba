// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "listswatcher.h"

#include <algorithm>
#include <chrono>
#include <iterator>
#include <utility>

namespace wakaba {

using namespace std::chrono_literals;

namespace {

ListsState stateOf(AlloyDataReadiness &lists, alloy_data_provider_t provider)
{
    const CefRefPtr<AlloyDataProviderStatus> status = lists.Get(provider);
    switch (status ? status->GetState() : ALLOY_DATA_FAILED) {
    case ALLOY_DATA_READY:
        return ListsState::Working;
    case ALLOY_DATA_LOADING:
        return ListsState::Loading;
    case ALLOY_DATA_NOT_CONFIGURED:
        // Each context has filters of its own, and none before its first page. When Alloy got
        // no lists at all, the other providers say the same, and are right.
        if (provider == ALLOY_DATA_PROVIDER_ADBLOCK_FILTERS)
            return ListsState::Loading;
        break;
    default:
        break;
    }
    return ListsState::Failed;
}

} // namespace

ListsState listsState(AlloyDataReadiness &lists)
{
    // Without the dictionaries, which have nothing to do with it.
    const ListsState states[] = {
            stateOf(lists, ALLOY_DATA_PROVIDER_ADBLOCK_DEFAULT_RESOURCES),
            stateOf(lists, ALLOY_DATA_PROVIDER_ADBLOCK_FILTER_CATALOG),
            stateOf(lists, ALLOY_DATA_PROVIDER_ADBLOCK_FILTERS),
            stateOf(lists, ALLOY_DATA_PROVIDER_LOCAL_DATA_FILES),
    };
    // One that failed is enough, whatever the others still do.
    for (const ListsState worst : {ListsState::Failed, ListsState::Loading}) {
        if (std::ranges::find(states, worst) != std::end(states))
            return worst;
    }
    return ListsState::Working;
}

ListsWatcher::ListsWatcher(CefRefPtr<CefRequestContext> context, std::function<void()> changed)
    : m_context(std::move(context)), m_changed(std::move(changed))
{
    m_again.setInterval(500ms);
    QObject::connect(&m_again, &QTimer::timeout, &m_again, [this] { ask(); });
    m_again.start();
    ask();
}

void ListsWatcher::ask()
{
    // Nothing when the profile is being locked.
    const CefRefPtr<AlloyDataReadiness> lists = AlloyGetDataReadiness(m_context);
    const ListsState state = lists ? listsState(*lists) : m_state;
    if (!lists || state != ListsState::Loading)
        m_again.stop();
    if (std::exchange(m_state, state) != state)
        m_changed();
}

} // namespace wakaba
