// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "contexts.h"
#include "listswatcher.h"
#include "sitegate.h"

#include "include/cef_request_context.h"

#include <functional>

namespace wakaba {

struct BrowsingContext::Native
{
    class Handler;

    Native();
    ~Native();

    CefRefPtr<Handler> handler;
    // Null until the context is ready.
    CefRefPtr<CefRequestContext> context;
    OpenPages *pages = nullptr;
    // Shared with the pages, which can be closed later.
    const std::shared_ptr<SiteGate> sites = std::make_shared<SiteGate>();
    // Empty where nobody needs to know.
    std::function<void()> activity;
    std::function<void()> pageChange;
    // Once there is a context.
    std::unique_ptr<ListsWatcher> lists;
};

} // namespace wakaba
