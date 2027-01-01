// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "listswatcher.h"

#include "include/alloy/alloy_request_context.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace wakaba {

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

bool blockAggressively(CefRefPtr<CefRequestContext> context)
{
    return AlloySetAdblockMode(context, ALLOY_ADBLOCK_AGGRESSIVE);
}

class ListsWatcher::Observer : public AlloyDataReadinessObserver
{
public:
    explicit Observer(ListsWatcher *owner) : m_owner(owner) { }
    void release() { m_owner = nullptr; }

    void OnDataReadinessChanged(CefRefPtr<AlloyDataReadiness> readiness) override
    {
        if (m_owner)
            m_owner->accept(readiness);
    }

private:
    ListsWatcher *m_owner;
    IMPLEMENT_REFCOUNTING(Observer);
};

ListsWatcher::ListsWatcher(CefRefPtr<CefRequestContext> context, std::function<void()> changed,
                           ListsReadiness access)
    : m_context(std::move(context)),
      m_changed(std::move(changed)),
      m_access(std::move(access)),
      m_observer(new Observer(this))
{
    m_refused = !m_access.blockAll(m_context);
    // Bind before reading so a change between the two cannot be lost.
    m_bound = m_access.observe(m_context, m_observer);
    accept(m_access.read(m_context));
}

ListsWatcher::~ListsWatcher()
{
    m_observer->release();
    if (m_bound)
        m_access.observe(m_context, nullptr);
}

void ListsWatcher::accept(CefRefPtr<AlloyDataReadiness> readiness)
{
    if (!readiness)
        return;
    const ListsState state = listsState(*readiness);
    if (std::exchange(m_state, state) != state)
        m_changed();
}

} // namespace wakaba
