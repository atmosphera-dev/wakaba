// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pageview.h"

#include "contexts_p.h"
#include "framesource.h"
#include "inputmapping.h"
#include "openpages.h"
#include "pageclient.h"

#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QPointer>
#include <QQuickWindow>
#include <QStyleHints>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace wakaba {

namespace {

constexpr int framesPerSecond = 60;
constexpr cef_color_t white = 0xffffffff;

ClickCounter clickCounter()
{
    const QStyleHints *hints = QGuiApplication::styleHints();
    return ClickCounter(std::chrono::milliseconds(hints->mouseDoubleClickInterval()),
                        hints->mouseDoubleClickDistance());
}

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
    ClickCounter clicks = clickCounter();
    QMetaObject::Connection windowVisibility;

    bool takesText = false;
    bool composing = false;
    QRectF textCursor;
    // Where the mouse was last, while it is over the page.
    std::optional<QPointF> lastHover;

    QSize viewSize() const
    {
        return QSizeF(std::ceil(q->width()), std::ceil(q->height())).toSize().expandedTo({1, 1});
    }

    qreal scale() const { return q->window() ? q->window()->effectiveDevicePixelRatio() : 1; }

    // Null until the page is open, and while it can't take any input.
    CefRefPtr<CefBrowserHost> host() const
    {
        return browser && !stopped ? browser->GetHost() : nullptr;
    }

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
    void setTakesText(bool value);
    void moveMouse(const QPointF &position, Qt::KeyboardModifiers modifiers,
                   Qt::MouseButtons buttons, bool left = false);
    void sendKey(const QKeyEvent &event);
    void enterText(const QString &text);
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
    result.cursorChanged = [this](const QCursor &cursor) { q->setCursor(cursor); };
    result.textInputChanged = [this](bool wanted) { setTakesText(wanted); };
    result.compositionMoved = [this](const QRect &area) {
        textCursor = area;
        q->updateInputMethod(Qt::ImCursorRectangle);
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
    browser->GetHost()->SetFocus(q->hasActiveFocus());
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
    q->unsetCursor();
    setTakesText(false);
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

void PageView::Private::setTakesText(bool value)
{
    if (takesText == value)
        return;
    takesText = value;
    composing = false;
    q->setFlag(ItemAcceptsInputMethod, value);
    q->updateInputMethod(Qt::ImEnabled);
}

void PageView::Private::moveMouse(const QPointF &position, Qt::KeyboardModifiers modifiers,
                                  Qt::MouseButtons buttons, bool left)
{
    if (const auto page = host())
        page->SendMouseMoveEvent(mouseEvent(position, modifiers, buttons), left);
}

void PageView::Private::sendKey(const QKeyEvent &event)
{
    const auto page = host();
    if (!page)
        return;
    const KeyInput input = keyInput(event);
    for (const CefKeyEvent &key : input.events)
        page->SendKeyEvent(key);
    if (!input.text.isEmpty())
        enterText(input.text);
}

void PageView::Private::enterText(const QString &text)
{
    host()->ImeCommitText(text.toStdU16String(), CefRange::InvalidRange(), 0);
    composing = false;
}

PageView::PageView(QQuickItem *parent) : QQuickItem(parent), d(std::make_unique<Private>(this))
{
    setFlag(ItemHasContents);
    setAcceptedMouseButtons(Qt::AllButtons);
    setAcceptHoverEvents(true);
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
    if (context) {
        connect(context, &BrowsingContext::readyChanged, this, [this] { d->openWhenPossible(); });
        // Its pages are closed with it. One that Alloy was still opening never says so.
        connect(context, &QObject::destroyed, this, [this] {
            d->release();
            d->clear();
        });
    }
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
    d->browser->GetHost()->SetFocus(hasActiveFocus());
    d->browser->Reload();
}

QVariant PageView::inputMethodQuery(Qt::InputMethodQuery query) const
{
    switch (query) {
    case Qt::ImEnabled:
        return d->takesText;
    case Qt::ImCursorRectangle:
        return d->textCursor;
    default:
        return QQuickItem::inputMethodQuery(query);
    }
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

void PageView::mousePressEvent(QMouseEvent *event)
{
    forceActiveFocus(Qt::MouseFocusReason);
    const auto button = mouseButton(event->button());
    const auto page = d->host();
    if (!button || !page) {
        event->ignore();
        return;
    }
    if (!d->composing)
        d->textCursor = QRectF(event->position(), QSizeF(1, 1));
    const int count = d->clicks.press(event->button(), event->position(),
                                      std::chrono::milliseconds(event->timestamp()));
    page->SendMouseClickEvent(mouseEvent(event->position(), event->modifiers(), event->buttons()),
                              *button, false, count);
}

void PageView::mouseReleaseEvent(QMouseEvent *event)
{
    const auto button = mouseButton(event->button());
    const auto page = d->host();
    if (!button || !page)
        return;
    page->SendMouseClickEvent(mouseEvent(event->position(), event->modifiers(), event->buttons()),
                              *button, true, d->clicks.current());
}

// Qt sends this after the second press, which was already counted.
void PageView::mouseDoubleClickEvent(QMouseEvent *event)
{
    event->accept();
}

void PageView::mouseMoveEvent(QMouseEvent *event)
{
    d->moveMouse(event->position(), event->modifiers(), event->buttons());
}

void PageView::mouseUngrabEvent()
{
    if (const auto page = d->host())
        page->SendCaptureLostEvent();
}

void PageView::hoverMoveEvent(QHoverEvent *event)
{
    // Qt tells the same place again after every new picture, even if nobody touches the
    // mouse. To Alloy that would be use, and a profile would never lock by itself while
    // a text cursor blinks.
    if (std::exchange(d->lastHover, event->position()) == event->position())
        return;
    d->moveMouse(event->position(), event->modifiers(), Qt::NoButton);
}

void PageView::hoverLeaveEvent(QHoverEvent *event)
{
    d->lastHover.reset();
    d->moveMouse(event->position(), event->modifiers(), Qt::NoButton, true);
}

void PageView::wheelEvent(QWheelEvent *event)
{
    const auto step = wheelStep(*event);
    const auto page = d->host();
    if (step && page)
        page->SendMouseWheelEvent(step->event, step->delta.x(), step->delta.y());
}

void PageView::keyPressEvent(QKeyEvent *event)
{
    d->sendKey(*event);
}

void PageView::keyReleaseEvent(QKeyEvent *event)
{
    d->sendKey(*event);
}

void PageView::inputMethodEvent(QInputMethodEvent *event)
{
    const auto page = d->host();
    if (!page)
        return;
    // Alloy 0.1.0 doesn't count this as use, and would lock a profile in mid-sentence.
    if (d->context)
        d->context->noteActivity();
    const Composition input = composition(*event);
    if (!input.commit.isEmpty())
        d->enterText(input.commit);
    if (!input.preedit.isEmpty()) {
        page->ImeSetComposition(input.preedit.toStdU16String(), input.underlines,
                                CefRange::InvalidRange(), input.selection);
        d->composing = true;
    } else if (d->composing) {
        page->ImeCancelComposition();
        d->composing = false;
    }
}

void PageView::focusInEvent(QFocusEvent *event)
{
    QQuickItem::focusInEvent(event);
    if (const auto page = d->host())
        page->SetFocus(true);
}

void PageView::focusOutEvent(QFocusEvent *event)
{
    QQuickItem::focusOutEvent(event);
    if (const auto page = d->host())
        page->SetFocus(false);
}

} // namespace wakaba
