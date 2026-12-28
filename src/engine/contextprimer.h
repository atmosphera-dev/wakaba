// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "include/cef_request_context.h"

namespace wakaba {

// Starts native context services without creating a user page or a navigation
// entry in one. It owns no view, source, title or accessibility surface.
class ContextPrimer
{
public:
    explicit ContextPrimer(CefRefPtr<CefRequestContext> context);
    ~ContextPrimer();
    bool start();

private:
    class Client;
    CefRefPtr<Client> m_client;
    CefRefPtr<CefRequestContext> m_context;
};

// Native browser lifetimes must end before CefShutdown. This is separate from
// OpenPages of the user, including its close/quit counts.
void finishContextPrimers();

} // namespace wakaba
