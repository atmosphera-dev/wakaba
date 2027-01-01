// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "siterequests.h"

#include "include/alloy/alloy_guard.h"
#include "include/alloy/alloy_request_context.h"

#include <utility>

namespace wakaba {

namespace {

SiteAnswer answerFor(const SiteGate &sites, CefRefPtr<CefRequest> request)
{
    return sites.part(QUrl::fromEncoded(QByteArray::fromStdString(request->GetURL().ToString())));
}

// Stays with a request that may go on, because the answer can lead elsewhere. Alloy asks again
// then.
class PartHandler : public CefResourceRequestHandler
{
public:
    explicit PartHandler(std::shared_ptr<const SiteGate> sites) : m_sites(std::move(sites)) { }

    ReturnValue OnBeforeResourceLoad(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
                                     CefRefPtr<CefRequest> request, CefRefPtr<CefCallback>) override
    {
        return answerFor(*m_sites, request) == SiteAnswer::Opens ? RV_CONTINUE : RV_CANCEL;
    }

private:
    const std::shared_ptr<const SiteGate> m_sites;

    IMPLEMENT_REFCOUNTING(PartHandler);
};

class ContextHandler : public CefRequestContextHandler
{
public:
    explicit ContextHandler(std::shared_ptr<const SiteGate> sites) : m_sites(std::move(sites)) { }

    CefRefPtr<CefResourceRequestHandler> GetResourceRequestHandler(CefRefPtr<CefBrowser>,
                                                                   CefRefPtr<CefFrame>,
                                                                   CefRefPtr<CefRequest> request,
                                                                   bool, bool, const CefString &,
                                                                   bool &disableDefault) override
    {
        return partHandler(m_sites, request, disableDefault);
    }

private:
    const std::shared_ptr<const SiteGate> m_sites;

    IMPLEMENT_REFCOUNTING(ContextHandler);
};

} // namespace

CefRefPtr<CefResourceRequestHandler> partHandler(const std::shared_ptr<const SiteGate> &sites,
                                                 CefRefPtr<CefRequest> request,
                                                 bool &disableDefault)
{
    if (!sites->refusesParts())
        return nullptr;
    if (answerFor(*sites, request) == SiteAnswer::Opens)
        return new PartHandler(sites);
    // Without a handler that cancels it.
    disableDefault = true;
    return nullptr;
}

CefRefPtr<CefRequestContextHandler> siteContextHandler(std::shared_ptr<const SiteGate> sites)
{
    return new ContextHandler(std::move(sites));
}

bool tellEngine(CefRefPtr<CefRequestContext> context, const SiteLists &lists)
{
    std::vector<CefString> hosts;
    for (const QString &site : sitesWithoutExceptions(lists))
        hosts.push_back(site.contains(u':') ? '[' + site.toStdString() + ']' : site.toStdString());
    const auto policy = AlloyCreateParentalPolicy(0, hosts);
    if (!policy || !AlloySetParentalPolicy(context, policy))
        return false;
    // Alloy keeps these in the profile, and prepares its filters again for each change.
    const std::string filters = socketFilters(lists).toStdString();
    CefString before;
    return AlloyGetAdBlockCustomFilters(context, before)
            && (before.ToString() == filters || AlloySetAdBlockCustomFilters(context, filters));
}

} // namespace wakaba
