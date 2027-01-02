// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "contexts.h"
#include "listswatcher.h"
#include "sitegate.h"
#include "startpage.h"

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
    std::shared_ptr<SiteGate> sites = std::make_shared<SiteGate>();
    // Shared in the same way.
    std::shared_ptr<StartPage> startPage = std::make_shared<StartPage>();
    // Empty where nobody needs to know.
    std::function<void()> activity;
    std::function<void()> pageChange;
    // Whether what a site has stored is damaged. Empty where nothing is kept on disk.
    std::function<void(const QUrl &site, std::function<void(bool isDamaged)>)> damageAsked;
    // Once there is a context.
    std::unique_ptr<ListsWatcher> lists;
};

} // namespace wakaba
