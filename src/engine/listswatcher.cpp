// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "listswatcher.h"

#include "include/cef_task.h"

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

bool listsAllowBrowsing(ListsState state)
{
    return state == ListsState::Working || state == ListsState::Failed;
}

class ListsWatcher::Observer : public AlloyDataReadinessObserver
{
public:
    void OnDataReadinessChanged(CefRefPtr<AlloyDataReadiness>) override { }

private:
    IMPLEMENT_REFCOUNTING(Observer);
};

ListsWatcher::ListsWatcher(CefRefPtr<CefRequestContext> context, std::function<void()> changed,
                           Read read, Observe observe)
    : m_read(read ? std::move(read) : Read([context] { return AlloyGetDataReadiness(context); })),
      m_observe(observe ? std::move(observe) : Observe([context](auto observer) {
          if (!context || !CefCurrentlyOn(TID_UI))
              return false;
          // Native snapshots are unavailable for locked or retired contexts.
          if (observer && !AlloyGetDataReadiness(context))
              return false;
          return AlloyObserveDataReadiness(context, std::move(observer));
      })),
      m_changed(std::move(changed))
{
    // Poll because Alloy 0.3.1 readiness observers can outlive a locked profile.
    m_again.setInterval(50ms);
    QObject::connect(&m_again, &QTimer::timeout, &m_again, [this] { ask(); });
    m_again.start();
    ask();
}

ListsWatcher::~ListsWatcher()
{
    finish();
}

void ListsWatcher::ask()
{
    if (m_finished)
        return;
    if (!m_started)
        m_started = startOwner();
    // Retry unavailable contexts and owners created later by a stateless document.
    accept(m_read());
}

bool ListsWatcher::startOwner()
{
    // Start an admitted owner and clear the registration in this same UI call.
    const CefRefPtr<Observer> observer = new Observer;
    if (!m_observe(observer))
        return false;
    return m_observe(nullptr);
}

void ListsWatcher::accept(CefRefPtr<AlloyDataReadiness> lists)
{
    if (m_finished || !lists)
        return;
    const ListsState state = listsState(*lists);
    if (state != ListsState::Loading)
        finish();
    if (std::exchange(m_state, state) != state)
        m_changed();
}

void ListsWatcher::finish()
{
    m_finished = true;
    m_again.stop();
}

void ListsWatcher::fail()
{
    finish();
    if (std::exchange(m_state, ListsState::Failed) != ListsState::Failed)
        m_changed();
}

} // namespace wakaba
