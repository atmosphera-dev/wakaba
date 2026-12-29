// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "include/alloy/alloy_status.h"

#include <functional>

namespace wakaba {

enum class ListsState {
    // Alloy still reads some of them. It lets requests wait until it knows the filters.
    Loading,
    Working,
    // Alloy can't block ads and trackers: it has no filter lists or can't use one of them.
    Failed,
};

ListsState listsState(AlloyDataReadiness &lists);
bool blockAggressively(CefRefPtr<CefRequestContext> context);

// The calls to Alloy. Tests put their own in place.
struct ListsReadiness
{
    // Blocks as much as the lists allow. False when Alloy refuses.
    std::function<bool(CefRefPtr<CefRequestContext>)> blockAll = &blockAggressively;
    std::function<CefRefPtr<AlloyDataReadiness>(CefRefPtr<CefRequestContext>)> read =
            AlloyGetDataReadiness;
    std::function<bool(CefRefPtr<CefRequestContext>, CefRefPtr<AlloyDataReadinessObserver>)>
            observe = AlloyObserveDataReadiness;
};

// Turns blocking on in one context and finds out whether the filter lists work there.
// The observer is retired before unbinding, including after native profile locking.
class ListsWatcher
{
public:
    ListsWatcher(CefRefPtr<CefRequestContext> context, std::function<void()> changed,
                 ListsReadiness access = {});
    ~ListsWatcher();

    ListsWatcher(const ListsWatcher &) = delete;
    ListsWatcher &operator=(const ListsWatcher &) = delete;

    bool failed() const { return m_refused || m_state == ListsState::Failed; }

private:
    class Observer;
    void accept(CefRefPtr<AlloyDataReadiness> readiness);

    const CefRefPtr<CefRequestContext> m_context;
    const std::function<void()> m_changed;
    const ListsReadiness m_access;
    const CefRefPtr<Observer> m_observer;
    ListsState m_state = ListsState::Loading;
    bool m_bound = false;
    bool m_refused = false;
};

} // namespace wakaba
