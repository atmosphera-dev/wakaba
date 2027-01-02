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
        m_owner->watchLists();
        emit m_owner->readyChanged();
    }

private:
    BrowsingContext *m_owner;

    IMPLEMENT_REFCOUNTING(Handler);
};

// Here, because Handler is not known elsewhere.
BrowsingContext::Native::Native() = default;
BrowsingContext::Native::~Native() = default;

BrowsingContext::BrowsingContext(OpenPages *pages, QObject *parent, Mode mode)
    : QObject(parent), m_mode(mode), d(std::make_unique<Native>())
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
    // Pages that are still closing share it.
    d->startPage->clear();
}

void BrowsingContext::open()
{
    // The handler gets the context when it can be used.
    if (m_mode == Mode::Guest)
        AlloyCreateMemoryRequestContext(d->handler);
    else
        AlloyCreateStatelessRequestContext(ALLOY_NETWORK_STATE_CUT, d->handler);
}

void BrowsingContext::close()
{
    if (!d->context)
        return;
    d->context = nullptr;
    d->activity = {};
    d->pageChange = {};
    d->lists.reset();
    emit readyChanged();
    emit unprotectedChanged();
}

void BrowsingContext::endWith(QObject *user)
{
    // Not at once: the views in a window go after it has said that.
    connect(user, &QObject::destroyed, this, &QObject::deleteLater);
}

void BrowsingContext::notePageChange()
{
    if (d->pageChange)
        d->pageChange();
}

void BrowsingContext::noteActivity()
{
    if (d->activity)
        d->activity();
}

void BrowsingContext::setSites(const SiteLists &sites)
{
    d->sites->setLists(sites);
    emit sitesChanged();
}

void BrowsingContext::setUsualStartPage(const QByteArray &html, const QByteArray &picture)
{
    if (d->startPage->setUsual(html, picture))
        emit startPageChanged();
}

void BrowsingContext::setSavedStartPage(const QByteArray &html)
{
    if (d->startPage->setSaved(html))
        emit startPageChanged();
}

bool BrowsingContext::hasStartPage() const
{
    return d->startPage->exists();
}

bool BrowsingContext::isReady() const
{
    return d->context != nullptr;
}

bool BrowsingContext::isUnprotected() const
{
    return d->lists && d->lists->failed();
}

void BrowsingContext::watchLists()
{
    if (!d->context)
        return;
    // Both constructors reach here with an initialized context, before a view can use it.
    d->lists = std::make_unique<ListsWatcher>(d->context, [this] { emit unprotectedChanged(); });
    emit unprotectedChanged();
}

const BrowsingContext::Native &BrowsingContext::native() const
{
    return *d;
}

} // namespace wakaba
