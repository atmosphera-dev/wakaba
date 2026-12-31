// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "sitegate.h"

#include "include/cef_request_context_handler.h"
#include "include/cef_resource_request_handler.h"

#include <memory>

// Nothing comes from the blocked sites of a profile, also not into other pages. For pages
// themselves see OwnPageAnswers.
//
// Alloy asks about each request, and about each address it is sent on to. It doesn't ask about
// WebSockets and WebRTC, so it is told about these beforehand. What that leaves open is a WebRTC
// connection to a site that has an allowed one below it, or to a name below a blocked subdomain.
namespace wakaba {

// For what a page asks for. Null when the request may go on by itself. Called on Alloy's IO
// thread.
CefRefPtr<CefResourceRequestHandler> partHandler(const std::shared_ptr<const SiteGate> &sites,
                                                 CefRefPtr<CefRequest> request,
                                                 bool &disableDefault);

// The same for requests that belong to no page, like those of a service worker.
CefRefPtr<CefRequestContextHandler> siteContextHandler(std::shared_ptr<const SiteGate> sites);

// Has to be told again for each unlock. Returns false when Alloy refuses.
bool tellEngine(CefRefPtr<CefRequestContext> context, const SiteLists &lists);

} // namespace wakaba
