// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "contexts_p.h"

#include "include/alloy/alloy_request_context.h"

namespace wakaba {

class BrowsingContext::Native::Handler : public CefRequestContextHandler
{
public:
    explicit Handler(BrowsingContext *owner) : m_owner(owner) { }

    // Alloy can keep the handler longer than the context's owner exists.
    void release() { m_owner = nullptr; }

    void OnRequestContextInitialized(CefRefPtr<CefRequestContext> context) override
    {
        if (!m_owner)
            return;
        m_owner->d->context = context;
        emit m_owner->readyChanged();
    }

private:
    BrowsingContext *m_owner;

    IMPLEMENT_REFCOUNTING(Handler);
};

BrowsingContext::BrowsingContext(OpenPages *pages, QObject *parent)
    : QObject(parent), d(std::make_unique<Native>())
{
    d->pages = pages;
    d->handler = new Native::Handler(this);
}

BrowsingContext::~BrowsingContext()
{
    d->handler->release();
}

void BrowsingContext::open()
{
    // The handler gets the context when it can be used.
    AlloyCreateStatelessRequestContext(ALLOY_NETWORK_STATE_CUT, d->handler);
}

bool BrowsingContext::isReady() const
{
    return d->context != nullptr;
}

const BrowsingContext::Native &BrowsingContext::native() const
{
    return *d;
}

} // namespace wakaba
