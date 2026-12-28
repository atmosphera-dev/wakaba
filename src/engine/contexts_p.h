// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "contexts.h"
#include "listswatcher.h"

#include "include/cef_request_context.h"

#include <functional>

namespace wakaba {

class ContextPrimer;

struct BrowsingContext::Native
{
    class Handler;

    Native();
    ~Native();

    CefRefPtr<Handler> handler;
    // Null until the context is ready.
    CefRefPtr<CefRequestContext> context;
    OpenPages *pages = nullptr;
    // Empty where nobody needs to know.
    std::function<void()> activity;
    // Once there is a context.
    std::unique_ptr<ListsWatcher> lists;
    std::unique_ptr<ContextPrimer> primer;
    bool browsingWanted = false;
    bool closed = false;
};

} // namespace wakaba
