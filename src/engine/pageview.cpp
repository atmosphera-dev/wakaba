// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pageview.h"

#include "contexts_p.h"
#include "framesource.h"
#include "openpages.h"
#include "pageclient.h"

#include <QPointer>
#include <QQuickWindow>

#include <cmath>

namespace wakaba {

namespace {

constexpr int framesPerSecond = 60;
constexpr cef_color_t white = 0xffffffff;

} // namespace

struct PageView::Private
{
    explicit Private(PageView *item) : q(item) { }

    PageView *q;
    QPointer<BrowsingContext> context;
    QUrl address;
    bool stopped = false;

    CefRefPtr<PageClient> client;
    CefRefPtr<CefBrowser> browser;
    QUrl loadedAddress;

    CpuFrameSource frames;
    QMetaObject::Connection windowVisibility;

    QSize viewSize() const
    {
        return QSizeF(std::ceil(q->width()), std::ceil(q->height())).toSize().expandedTo({1, 1});
    }

    qreal scale() const { return q->window() ? q->window()->effectiveDevicePixelRatio() : 1; }

    void openWhenPossible();
    PageClient::Callbacks callbacks();
    void created(CefRefPtr<CefBrowser> newBrowser);
    void load();
    void close();
    void release();
    void clear();
    void updateHidden();
    void updateScale();
    void setStopped(bool value);
};

void PageView::Private::openWhenPossible()
{
    if (client || !q->isComponentComplete() || !context || !context->isReady() || address.isEmpty()
        || !q->window() || q->size().isEmpty())
        return;

    CefWindowInfo window;
    window.SetAsWindowless(0);
    CefBrowserSettings settings;
    settings.windowless_frame_rate = framesPerSecond;
    settings.background_color = white;

    // A context that is ready is never null. Alloy would take null for its own
    // global context.
    const BrowsingContext::Native &native = context->native();
    client = new PageClient(callbacks(), native.pages);
    loadedAddress = address;
    native.pages->creating();
    if (!CefBrowserHost::CreateBrowser(window, client, address.toEncoded().toStdString(), settings,
                                       nullptr, native.context)) {
        native.pages->notCreated();
        release();
    }
}

PageClient::Callbacks PageView::Private::callbacks()
{
    PageClient::Callbacks result;
    result.viewSize = [this] { return viewSize(); };
    result.scale = [this] { return scale(); };
    result.created = [this](auto newBrowser) { created(newBrowser); };
    result.pagePainted = [this](const void *pixels, const QSize &size) {
        frames.setPage(pixels, size, scale());
        q->update();
    };
    result.menuPainted = [this](const void *pixels, const QSize &size) {
        frames.setMenu(pixels, size);
        q->update();
    };
    result.menuMoved = [this](const QRect &area) {
        frames.setMenuArea(area);
        q->update();
    };
    result.menuHidden = [this] {
        frames.hideMenu();
        q->update();
    };
    result.processGone = [this] { setStopped(true); };
    result.closed = [this] {
        release();
        clear();
    };
    return result;
}

// The item may have changed while Alloy was opening the page.
void PageView::Private::created(CefRefPtr<CefBrowser> newBrowser)
{
    browser = newBrowser;
    updateScale();
    updateHidden();
    if (loadedAddress != address)
        load();
}

void PageView::Private::load()
{
    loadedAddress = address;
    setStopped(false);
    browser->GetMainFrame()->LoadURL(address.toEncoded().toStdString());
}

void PageView::Private::close()
{
    const auto closing = browser;
    release();
    if (closing)
        closing->GetHost()->CloseBrowser(false);
}

void PageView::Private::release()
{
    if (client)
        client->release();
    client = nullptr;
    browser = nullptr;
}

// Leaves nothing of the last page behind in the item.
void PageView::Private::clear()
{
    frames.clear();
    q->update();
}

void PageView::Private::updateHidden()
{
    if (!browser)
        return;
    const QQuickWindow *window = q->window();
    const bool shown = window && q->isVisible() && window->isVisible()
            && window->visibility() != QWindow::Minimized;
    browser->GetHost()->WasHidden(!shown);
}

void PageView::Private::updateScale()
{
    if (!browser)
        return;
    browser->GetHost()->NotifyScreenInfoChanged();
    browser->GetHost()->WasResized();
}

void PageView::Private::setStopped(bool value)
{
    if (stopped == value)
        return;
    stopped = value;
    if (stopped)
        clear();
    emit q->stoppedChanged();
}

PageView::PageView(QQuickItem *parent) : QQuickItem(parent), d(std::make_unique<Private>(this))
{
    setFlag(ItemHasContents);
}

PageView::~PageView()
{
    d->close();
}

BrowsingContext *PageView::context() const
{
    return d->context;
}

void PageView::setContext(BrowsingContext *context)
{
    if (d->context == context || d->client)
        return;
    if (d->context)
        d->context->disconnect(this);
    d->context = context;
    if (context)
        connect(context, &BrowsingContext::readyChanged, this, [this] { d->openWhenPossible(); });
    emit contextChanged();
    d->openWhenPossible();
}

QUrl PageView::address() const
{
    return d->address;
}

void PageView::setAddress(const QUrl &address)
{
    if (d->address == address)
        return;
    d->address = address;
    emit addressChanged();
    if (d->browser && !address.isEmpty())
        d->load();
    else
        d->openWhenPossible();
}

bool PageView::isStopped() const
{
    return d->stopped;
}

void PageView::reload()
{
    if (!d->browser)
        return;
    d->setStopped(false);
    d->browser->Reload();
}

void PageView::componentComplete()
{
    QQuickItem::componentComplete();
    d->openWhenPossible();
}

void PageView::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() == oldGeometry.size())
        return;
    if (d->browser)
        d->browser->GetHost()->WasResized();
    else
        d->openWhenPossible();
    update();
}

void PageView::itemChange(ItemChange change, const ItemChangeData &data)
{
    switch (change) {
    case ItemSceneChange:
        disconnect(d->windowVisibility);
        if (data.window) {
            d->windowVisibility = connect(data.window, &QWindow::visibilityChanged, this,
                                          [this] { d->updateHidden(); });
        }
        d->updateScale();
        d->updateHidden();
        d->openWhenPossible();
        break;
    case ItemDevicePixelRatioHasChanged:
        d->updateScale();
        break;
    case ItemVisibleHasChanged:
        d->updateHidden();
        break;
    default:
        break;
    }
    QQuickItem::itemChange(change, data);
}

QSGNode *PageView::updatePaintNode(QSGNode *node, UpdatePaintNodeData *)
{
    return d->frames.updateNode(node, window(), boundingRect());
}

} // namespace wakaba
