// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "include/alloy/alloy_status.h"

#include <QTimer>

#include <functional>

namespace wakaba {

enum class ListsState {
    // Native filters still load. The context must not start a network page yet.
    Loading,
    Working,
    // Alloy can't block ads and trackers: it has no filter lists or can't use one of them.
    Failed,
};

ListsState listsState(AlloyDataReadiness &lists);
bool listsAllowBrowsing(ListsState state);

// Finds out whether the filter lists work in one context.
//
// Starts the native owner with a synchronous register/clear pair, then polls.
// Polling also covers unavailable contexts and later stateless owners.
class ListsWatcher
{
public:
    using Read = std::function<CefRefPtr<AlloyDataReadiness>()>;
    using Observe = std::function<bool(CefRefPtr<AlloyDataReadinessObserver>)>;
    ListsWatcher(CefRefPtr<CefRequestContext> context, std::function<void()> changed,
                 Read read = {}, Observe observe = {});
    ~ListsWatcher();

    ListsWatcher(const ListsWatcher &) = delete;
    ListsWatcher &operator=(const ListsWatcher &) = delete;

    bool failed() const { return m_state == ListsState::Failed; }
    ListsState state() const { return m_state; }
    // A native initializer failed; use the same unprotected path as failed lists.
    void fail();

private:
    class Observer;
    void ask();
    bool startOwner();
    void accept(CefRefPtr<AlloyDataReadiness> lists);
    void finish();

    const Read m_read;
    const Observe m_observe;
    const std::function<void()> m_changed;
    bool m_started = false;
    bool m_finished = false;
    ListsState m_state = ListsState::Loading;
    QTimer m_again;
};

} // namespace wakaba
