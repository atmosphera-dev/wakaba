// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "include/alloy/alloy_status.h"

#include <QTimer>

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

// Finds out whether the filter lists work in one context.
//
// It asks again and again until that is known. Alloy could also tell by itself, but in
// 0.2.0 it still does when the profile of the context is gone, and crashes.
class ListsWatcher
{
public:
    ListsWatcher(CefRefPtr<CefRequestContext> context, std::function<void()> changed);

    ListsWatcher(const ListsWatcher &) = delete;
    ListsWatcher &operator=(const ListsWatcher &) = delete;

    bool failed() const { return m_state == ListsState::Failed; }

private:
    void ask();

    const CefRefPtr<CefRequestContext> m_context;
    const std::function<void()> m_changed;
    ListsState m_state = ListsState::Loading;
    QTimer m_again;
};

} // namespace wakaba
