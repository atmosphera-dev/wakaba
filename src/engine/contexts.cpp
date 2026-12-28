// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "contexts_p.h"

#include "contextprimer.h"
#include "include/alloy/alloy_request_context.h"

#include <utility>

namespace wakaba {

class BrowsingContext::Native::Handler : public CefRequestContextHandler
{
public:
    explicit Handler(BrowsingContext *owner) : m_owner(owner) { }

    // Alloy can keep the handler longer than the context's owner exists.
    void release() { m_owner = nullptr; }

    void OnRequestContextInitialized(CefRefPtr<CefRequestContext> context) override
    {
        if (!m_owner || m_owner->d->closed)
            return;
        m_owner->d->context = context;
        m_owner->watchLists();
        emit m_owner->readyChanged();
        if (m_owner->d->browsingWanted)
            m_owner->prepareToBrowse();
    }

private:
    BrowsingContext *m_owner;

    IMPLEMENT_REFCOUNTING(Handler);
};

// Here, because Handler is not known elsewhere.
BrowsingContext::Native::Native() = default;
BrowsingContext::Native::~Native() = default;

BrowsingContext::BrowsingContext(OpenPages *pages, QObject *parent)
    : QObject(parent), d(std::make_unique<Native>())
{
    d->pages = pages;
    d->handler = new Native::Handler(this);
}

BrowsingContext::BrowsingContext(std::unique_ptr<Native> native, QObject *parent)
    : QObject(parent), d(std::move(native))
{
    watchLists();
}

BrowsingContext::~BrowsingContext()
{
    if (d->handler)
        d->handler->release();
}

void BrowsingContext::open()
{
    if (d->closed)
        return;
    // The handler gets the context when it can be used.
    AlloyCreateStatelessRequestContext(ALLOY_NETWORK_STATE_CUT, d->handler);
}

void BrowsingContext::prepareToBrowse()
{
    if (d->closed)
        return;
    d->browsingWanted = true;
    if (d->context && !d->lists)
        watchLists();
    if (!d->context || !d->lists || d->lists->state() != ListsState::Loading || d->primer)
        return;
    d->primer = std::make_unique<ContextPrimer>(d->context);
    if (!d->primer->start())
        d->lists->fail();
}

void BrowsingContext::close()
{
    if (std::exchange(d->closed, true))
        return;
    d->primer.reset();
    d->context = nullptr;
    d->activity = {};
    d->lists.reset();
    emit readyChanged();
    emit browsingReadyChanged();
    emit unprotectedChanged();
}

void BrowsingContext::endWith(QObject *user)
{
    // Not at once: the views in a window go after it has said that.
    connect(user, &QObject::destroyed, this, &QObject::deleteLater);
}

void BrowsingContext::noteActivity()
{
    if (d->activity)
        d->activity();
}

bool BrowsingContext::isReady() const
{
    return d->context != nullptr;
}

bool BrowsingContext::isBrowsingReady() const
{
    return d->context && d->lists && listsAllowBrowsing(d->lists->state());
}

bool BrowsingContext::isUnprotected() const
{
    return d->lists && d->lists->failed();
}

void BrowsingContext::watchLists()
{
    if (!d->context || d->lists)
        return;
    d->lists = std::make_unique<ListsWatcher>(d->context, [this] {
        // The initial snapshot can complete synchronously, before assignment.
        if (d->lists)
            listsChanged();
    });
    listsChanged();
}

void BrowsingContext::listsChanged()
{
    if (isBrowsingReady())
        d->primer.reset();
    emit unprotectedChanged();
    emit browsingReadyChanged();
}

const BrowsingContext::Native &BrowsingContext::native() const
{
    return *d;
}

} // namespace wakaba
