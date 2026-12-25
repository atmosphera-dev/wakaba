// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "contexts.h"

#include "include/cef_request_context.h"

namespace wakaba {

struct BrowsingContext::Native
{
    class Handler;

    CefRefPtr<Handler> handler;
    // Null until the context is ready.
    CefRefPtr<CefRequestContext> context;
    OpenPages *pages = nullptr;
};

} // namespace wakaba
