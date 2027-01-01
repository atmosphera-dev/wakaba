// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pageview.h"

#include "contexts_p.h"
#include "devtoolstransport.h"
#include "framesource.h"
#include "inputmapping.h"
#include "openpages.h"
#include "ownpages.h"
#include "pageclient.h"
#include "pageclosing.h"
#include "pagehandlers.h"
#include "popuprequest_p.h"

#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QPointer>
#include <QQuickWindow>
#include <QStyleHints>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace wakaba {

using namespace std::chrono_literals;

namespace {

constexpr int framesPerSecond = 60;
constexpr cef_color_t white = 0xffffffff;
// A page that doesn't close by itself is closed anyway after this.
constexpr auto closingPatience = 3s;
// Alloy only tells where the caret is when it has moved. Nothing after this means it stayed.
constexpr auto caretPatience = 500ms;

ClickCounter clickCounter()
{
    const QStyleHints *hints = QGuiApplication::styleHints();
    return ClickCounter(std::chrono::milliseconds(hints->mouseDoubleClickInterval()),
                        hints->mouseDoubleClickDistance());
}

// Names that end like this belong to nobody.
QUrl nowhere(quint64 question)
{
    return QUrl(QStringLiteral("https://nowhere.invalid/%1").arg(question));
}

bool isCloseQuestion(const QUrl &address)
{
    return address.scheme() == u"https" && address.host() == u"nowhere.invalid";
}

} // namespace

struct PageView::Private
{
    bool retired = false;
    explicit Private(PageView *item) : q(item)
    {
        ScriptWatch *scripts = transport->scripts();
        QObject::connect(&dialogs, &PageDialogs::refused, scripts, &ScriptWatch::questionRefused);
        QObject::connect(&dialogs, &PageDialogs::silenced, scripts, &ScriptWatch::beImpatient);
        QObject::connect(&dialogs, &PageDialogs::endScriptWanted, scripts,
                         &ScriptWatch::endScripts);
        QObject::connect(scripts, &ScriptWatch::pageBusyChanged, &dialogs,
                         [this, scripts] { dialogs.setPageBusy(scripts->isPageBusy()); });
        // Not from inside of Alloy's own work.
        QObject::connect(
                scripts, &ScriptWatch::pageHopeless, q,
                [this] {
                    if (browser && !ownPages.showStopped(QUrl(shownAddress)))
                        setStopped(true);
                },
                Qt::QueuedConnection);
        // What the page asks has to be seen where it belongs.
        QObject::connect(&dialogs, &PageDialogs::changed, &fullScreen, [this] {
            if (dialogs.kind() != PageDialogs::Kind::None)
                fullScreen.leave();
        });
        QObject::connect(&files, &FileRequest::changed, &fullScreen, [this] {
            if (files.kind() != FileRequest::Kind::None)
                fullScreen.leave();
        });
        closingTime.setSingleShot(true);
        QObject::connect(&dialogs, &PageDialogs::stayed, q, [this] {
            closingTime.stop();
            if (closeQuestion.asking())
                endLoading();
            closeQuestion.cancel();
            // Nobody was bothered with the lists of sites meanwhile.
            QMetaObject::invokeMethod(q, [this] { checkSites(); }, Qt::QueuedConnection);
        });
        QObject::connect(&dialogs, &PageDialogs::startedOver, q, [this] {
            if (client)
                client->startOver();
        });
        QObject::connect(&closingTime, &QTimer::timeout, q, [this] { closeAnyway(); });
        caretTime.setSingleShot(true);
        QObject::connect(&caretTime, &QTimer::timeout, q, [this] { stopWaitingForCaret(); });
        // After the menu, once it is clear where the keyboard went.
        QObject::connect(
                &target, &PageTarget::changed, q, [this] { checkFocus(); }, Qt::QueuedConnection);
    }

    PageView *q;
    QPointer<BrowsingContext> context;
    QUrl address;
    // The address asked for, or that of an own page.
    QUrl wanted;
    // Where to go when no connection to that is possible.
    QUrl otherwise;
    // The address asked for, until its page is there or it is given up. It says nothing
    // about the page that is still shown.
    QString pendingAddress;
    // Whether a page was asked for and didn't arrive yet, and whether there is one.
    bool expecting = false;
    bool hasPage = false;
    bool empty = true;
    // Whether the user clicked or typed something since the page last opened another one.
    bool mayOpenAnother = false;
    QPointer<DownloadList> downloads;
    bool stopped = false;
    bool awake = false;
    // Since the page's process ended, until another page arrives.
    bool processGone = false;
    quint64 navigation = 0;

    CefRefPtr<PageClient> client;
    CefRefPtr<CefBrowser> browser;
    QUrl loadedAddress;
    const std::shared_ptr<DevToolsTransport> transport = std::make_shared<DevToolsTransport>();

    PageDialogs dialogs;
    PageTarget target;
    FileRequest files;
    PageSearch search{{
            .isPossible = [this] { return host() && hasPage; },
            .find =
                    [this](const QString &words) {
                        if (const auto page = host()) {
                            page->StopFinding(false);
                            findNext(words, true);
                        }
                    },
            .step = [this](bool forward) { findNext(search.words(), forward); },
            .stop =
                    [this] {
                        if (browser)
                            browser->GetHost()->StopFinding(true);
                    },
    }};
    PageFullScreen fullScreen{{
            .isPossible =
                    [this] {
                        return host() && q->isVisible() && isShown()
                                && dialogs.kind() == PageDialogs::Kind::None
                                && files.kind() == FileRequest::Kind::None;
                    },
            .site = [this] { return siteName(QUrl(shownAddress)); },
            // Not from inside of Alloy's own work.
            .leave =
                    [this] {
                        const auto leave = [this] {
                            // The size of the view may stay, so the page has to be told.
                            if (browser && !fullScreen.isActive())
                                browser->GetHost()->ExitFullscreen(false);
                        };
                        QMetaObject::invokeMethod(q, leave, Qt::QueuedConnection);
                    },
    }};
    QTimer closingTime;
    // The page is asked whether it may be closed, but stays open for now.
    PageCloseQuestion closeQuestion;
    // It was too busy to answer.
    bool owesAnswer = false;
    // Where the first page of this tab was to come from, when the question ended that.
    QUrl firstPage;
    // See hasGoneOn().
    bool goneOn = false;

    QString shownAddress;
    QString title;
    PageClient::Loading loading;

    OwnPages ownPages{{
            .load = [this](const QUrl &page) { navigate(page); },
            .followed =
                    [this](const QUrl &page) {
                        const auto go = [this, page, choice = navigation] {
                            if (browser && choice == navigation)
                                navigate(page);
                        };
                        QMetaObject::invokeMethod(q, go, Qt::QueuedConnection);
                    },
            .refused =
                    [this](const QUrl &site) {
                        dialogs.redirected();
                        showClosed(site);
                    },
            .wentBack =
                    [this] {
                        const auto go = [this, choice = navigation] {
                            if (choice == navigation)
                                goBack(Past::Refused);
                        };
                        QMetaObject::invokeMethod(q, go, Qt::QueuedConnection);
                    },
            .placesAsked = [this](OtherPlaces &places) { emit q->placesAsked(&places); },
            .placeChosen =
                    [this](const OtherPlaces::Place &place, const QUrl &site) {
                        const auto go = [this, place, site, choice = navigation] {
                            if (choice == navigation)
                                emit q->placeChosen(place.kind, place.name, site);
                        };
                        QMetaObject::invokeMethod(q, go, Qt::QueuedConnection);
                    },
            .damageAsked =
                    [this](const QUrl &site, const std::function<void(bool)> &answer) {
                        const auto ask = context ? context->native().damageAsked : nullptr;
                        if (!ask) {
                            answer(false);
                            return;
                        }
                        ask(site, [self = QPointer(q), answer](bool isDamaged) {
                            if (self)
                                answer(isDamaged);
                        });
                    },
            // No page arrives for it.
            .engineSaid =
                    [this](const QUrl &address) {
                        setShownAddress(QString::fromLatin1(address.toEncoded()));
                    },
            .changed =
                    [this] {
                        emit q->ownPageChanged();
                        updateEmpty();
                    },
    }};

    CpuFrameSource frames;
    ClickCounter clicks = clickCounter();
    QMetaObject::Connection windowVisibility;

    bool takesText = false;
    bool composing = false;
    // Unknown from each commit until Alloy tells it.
    CefRange textSelection = CefRange::InvalidRange();
    CefRange lastSelection = CefRange::InvalidRange();
    CefRange compositionRange = CefRange::InvalidRange();
    PendingInputMethods pendingInput;
    QTimer caretTime;
    QRectF textCursor;
    // Where the mouse was last, while it is over the page.
    std::optional<QPointF> lastHover;

    // A movement the page has not been told about.
    struct Movement
    {
        QPointF position;
        Qt::KeyboardModifiers modifiers;
    };
    bool mouseHeld = false;
    std::optional<Movement> heldMovement;
    // From forgetMovement() until the mouse moves.
    bool mouseForgotten = false;

    QSize viewSize() const
    {
        return QSizeF(std::ceil(q->width()), std::ceil(q->height())).toSize().expandedTo({1, 1});
    }

    qreal scale() const { return q->window() ? q->window()->effectiveDevicePixelRatio() : 1; }

    void findNext(const QString &words, bool forward) const
    {
        // Without the last one, Alloy only counts.
        if (const auto page = host())
            page->Find(words.toStdU16String(), forward, false, true);
    }

    // Null until the page is open, and while it can't take any input.
    CefRefPtr<CefBrowserHost> host() const
    {
        return browser && !stopped && !ownPages.isComing() ? browser->GetHost() : nullptr;
    }

    void openWhenPossible();
    void makeClient();
    PageClient::Callbacks callbacks();
    void created(CefRefPtr<CefBrowser> newBrowser);
    void go(const QUrl &destination, const QUrl &alternative = {});
    void setShownAddress(const QString &shown);
    void setPendingAddress(const QUrl &destination);
    void setPage(bool isExpected, bool isThere);
    void endLoading();
    void updateEmpty();
    void load();
    void navigate(const QUrl &destination);
    enum class Past { Closed, Refused };
    // What Back goes past from the page that is there.
    Past pastHere() const
    {
        return ownPages.refusal() == SiteAnswer::Opens ? Past::Closed : Past::Refused;
    }
    int stepsBack(Past what, bool fromHere = false) const;
    void goBack(Past what);
    void showClosed(const QUrl &site);
    bool mayFetch(const QUrl &address);
    bool isWrongPage() const;
    void askAgain();
    void checkSites();
    bool hasSentForm() const;
    void leave();
    void close();
    void release();
    void clear();
    void forget(bool requested = false);
    void endRequests();
    void startClosing();
    void closeAnyway();
    void answerMayClose();
    void askQuestion(quint64 serial);
    void askNextDocument();
    void repeatQuestion(quint64 serial);
    void refuseQuestion();
    void checkFocus();
    // Whether the user is on this page.
    bool isShown() const;
    void updateHidden();
    void updateScale();
    void setStopped(bool value);
    void stopTrying();
    void setTakesText(bool value);
    void moveMouse(const QPointF &position, Qt::KeyboardModifiers modifiers,
                   Qt::MouseButtons buttons, bool left = false);
    void sendKey(const QKeyEvent &event);
    void enterText(const QString &text, const CefRange &replacement = CefRange::InvalidRange());
    bool sendPendingInput();
    void stopWaitingForCaret();
};

void PageView::Private::openWhenPossible()
{
    if (client || !q->isComponentComplete() || !context || !context->isReady() || wanted.isEmpty()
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
    makeClient();
    loadedAddress = wanted;
    ownPages.setAttempts(wanted, otherwise);
    native.pages->creating();
    if (!CefBrowserHost::CreateBrowser(window, client, wanted.toEncoded().toStdString(), settings,
                                       nullptr, native.context)) {
        native.pages->notCreated();
        release();
    }
}

void PageView::Private::makeClient()
{
    ownPages.setSites(context->native().sites);
    client = new PageClient(
            callbacks(),
            {handlerFor(&dialogs), handlerFor(&target), handlerFor(&files), handlerFor(&search)},
            context->native().pages, ownPages.answers());
    client->setDownloads(downloads);
}

PageClient::Callbacks PageView::Private::callbacks()
{
    PageClient::Callbacks result;
    result.viewSize = [this] { return viewSize(); };
    result.scale = [this] { return scale(); };
    result.created = [this](auto newBrowser) { created(newBrowser); };
    result.pagePainted = [this](const void *pixels, const QSize &size) {
        // The engine's own message, which nobody needs to see.
        if (ownPages.isComing())
            return;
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
    result.selectionChanged = [this](const CefRange &range) {
        textSelection = range;
        lastSelection = range;
        sendPendingInput();
        q->updateInputMethod(Qt::ImCursorPosition | Qt::ImAnchorPosition);
    };
    result.compositionChanged = [this](const CefRange &range) {
        compositionRange = range;
        sendPendingInput();
    };
    result.addressChanged = [this](const QString &shown) {
        setShownAddress(shown);
        if (context)
            context->notePageChange();
    };
    result.titleChanged = [this](const QString &newTitle) {
        if (ownPages.isComing())
            return;
        title = OwnPages::titleToShow(newTitle);
        emit q->titleChanged();
    };
    result.fullScreenChanged = [this](bool full) { fullScreen.pageChanged(full); };
    result.loadingChanged = [this](const PageClient::Loading &state) {
        if (!state.loading && context)
            context->notePageChange();
        // It only looks like that; see askToClose().
        if (closeQuestion.asking()) {
            const auto end = closeQuestion.loadingChanged(
                    state.loading, dialogs.kind() == PageDialogs::Kind::Close);
            if (end == PageCloseQuestion::End::Retry) {
                closingTime.stop();
                QMetaObject::invokeMethod(
                        q, [this, serial = closeQuestion.serial()] { repeatQuestion(serial); },
                        Qt::QueuedConnection);
            } else if (end == PageCloseQuestion::End::Refuse) {
                refuseQuestion();
            }
            return;
        }
        const bool ended = std::exchange(loading, state).loading && !state.loading;
        // For Alloy, the try to reach a site counts as well.
        loading.canGoBack = loading.canGoBack && stepsBack(pastHere()) > 0;
        if (!state.loading)
            dialogs.loadingEnded();
        // Without a page it was given up, or it was no page but a file.
        if (ended && !ownPages.isComing()) {
            ownPages.ended();
            setPage(false, hasPage);
        }
        emit q->loadingChanged();
    };
    result.mayGo = [this](const QUrl &destination, OwnPages::Source source) {
        if (isCloseQuestion(destination)) {
            // The page had nothing against leaving it, and that is all there was to ask.
            if (closeQuestion.asking() && destination == nowhere(closeQuestion.serial())
                && source == OwnPages::Source::Wakaba)
                answerMayClose();
            return false;
        }
        const bool allowed = ownPages.allows(destination, source);
        // The page itself goes somewhere else, and that ends what was asked for before.
        if (allowed && source == OwnPages::Source::Page)
            setPendingAddress({});
        return allowed;
    };
    result.linkFollowed = [this](const QUrl &destination) {
        goneOn = true;
        if (siteName(destination) != siteName(QUrl(shownAddress)))
            dialogs.followLink();
    };
    result.arrived = [this](const QString &shown) {
        processGone = false;
        const bool isNewest = ownPages.arrived(QUrl(shown));
        // Alloy tells about the address only later. Until then the last one would come back.
        setShownAddress(shown);
        // An earlier page doesn't end the wait for the one that was asked for after it.
        setPage(expecting && !isNewest, true);
        transport->scripts()->pageStarted();
        // The new page may already be on its way when the user closes the last one.
        const bool wasClosing = closingTime.isActive();
        endRequests();
        if (closeQuestion.moveToNextDocument())
            askNextDocument();
        else if (wasClosing)
            closeAnyway();
        emit q->arrived();
        // The lists of sites may have changed while it was on its way.
        QMetaObject::invokeMethod(q, [this] { checkSites(); }, Qt::QueuedConnection);
    };
    result.popupAsked = [this](PopupRequest &request) {
        // With Ctrl, too, these are only links to Wakaba.
        if (!OwnPages::isForSites(request.address)) {
            if (request.byUser)
                ownPages.allows(request.address, OwnPages::Source::Page);
            return;
        }
        // One for each click: for Alloy, a click counts for as many as the page likes.
        request.byUser = request.byUser && std::exchange(mayOpenAnother, false);
        emit q->popupAsked(&request);
    };
    result.failed = [this](cef_errorcode_t problem, const QUrl &destination) {
        if (ownPages.failed(problem, destination))
            return;
        setStopped(true);
        // Otherwise Alloy tries again every second. Not from inside of its own work on the page.
        QMetaObject::invokeMethod(q, [this] { stopTrying(); }, Qt::QueuedConnection);
    };
    result.processGone = [this] {
        processGone = true;
        clear();
        endRequests();
        if (!ownPages.showStopped(QUrl(shownAddress))) {
            ownPages.reset();
            setStopped(true);
        }
    };
    // A link that the user opened behind this tab can turn out to be a file.
    result.inUse = [this] { return isShown() || (expecting && !hasPage); };
    result.mayFetch = [this](const QUrl &file) { return mayFetch(file); };
    result.closed = [this](bool requested) { forget(requested); };
    return result;
}

// The item may have changed while Alloy was opening the page.
void PageView::Private::created(CefRefPtr<CefBrowser> newBrowser)
{
    browser = newBrowser;
    updateScale();
    updateHidden();
    browser->GetHost()->SetFocus(q->hasActiveFocus());
    transport->connect(browser);
    emit q->opened();
    if (loadedAddress != wanted)
        load();
}

void PageView::Private::go(const QUrl &destination, const QUrl &alternative)
{
    goneOn = true;
    firstPage.clear();
    wanted = destination;
    otherwise = alternative;
    setPendingAddress(destination);
    setPage(!wanted.isEmpty(), hasPage);
    if (browser && !wanted.isEmpty())
        load();
    else
        openWhenPossible();
}

// Told for each page, also when its address is the same.
void PageView::Private::setShownAddress(const QString &shown)
{
    // The address row is about the site, and not about where Wakaba says that it doesn't open.
    const QUrl address(shown);
    shownAddress = OwnPages::isForSites(address) ? shown : OwnPages::addressToShow(address);
    emit q->shownAddressChanged();
}

void PageView::Private::setPendingAddress(const QUrl &destination)
{
    const QString pending = OwnPages::addressToShow(destination);
    if (std::exchange(pendingAddress, pending) != pending)
        emit q->pendingAddressChanged();
}

void PageView::Private::setPage(bool isExpected, bool isThere)
{
    if (!isExpected)
        setPendingAddress({});
    const bool changed = std::exchange(expecting, isExpected) != isExpected;
    hasPage = isThere;
    updateEmpty();
    if (changed)
        emit q->loadingChanged();
}

// Nothing is on its way any more, whether Alloy tells that or not. While a page is asked if
// it may be closed, nobody listens; see loadingChanged.
void PageView::Private::endLoading()
{
    loading.loading = false;
    ownPages.ended();
    setPage(false, hasPage);
    emit q->loadingChanged();
}

void PageView::Private::updateEmpty()
{
    // A message in place of a page is something to see.
    const bool isEmpty = !expecting && !hasPage && !stopped && !ownPages.isEngineMessage();
    if (std::exchange(empty, isEmpty) != isEmpty)
        emit q->emptyChanged();
}

void PageView::Private::load()
{
    loadedAddress = wanted;
    leave();
    ownPages.setAttempts(wanted, otherwise);
    navigate(wanted);
}

void PageView::Private::navigate(const QUrl &destination)
{
    // Going to where the view is would add a step to the history. One of Wakaba's pages is
    // somewhere else than the site that it is about.
    const auto entry = browser->GetHost()->GetVisibleNavigationEntry();
    const bool isHere = entry
            && destination.matches(QUrl::fromEncoded(entry->GetURL().ToString().c_str()),
                                   QUrl::RemoveFragment);
    if (isHere && processGone && !hasSentForm())
        browser->Reload();
    else
        browser->GetMainFrame()->LoadURL(destination.toEncoded().toStdString());
}

// How far back the last page is; see OwnPages::stepsBack(). Those that are refused count only as
// Past::Closed.
int PageView::Private::stepsBack(Past what, bool fromHere) const
{
    class Visitor : public CefNavigationEntryVisitor
    {
    public:
        bool Visit(CefRefPtr<CefNavigationEntry> entry, bool isCurrent, int, int) override
        {
            before.append(QUrl::fromEncoded(entry->GetURL().ToString().c_str()));
            return !isCurrent;
        }
        // Up to the page that is there.
        QList<QUrl> before;

    private:
        IMPLEMENT_REFCOUNTING(Visitor);
    };
    const CefRefPtr<Visitor> visitor = new Visitor;
    if (browser)
        browser->GetHost()->GetNavigationEntries(visitor, false);
    return OwnPages::stepsBack(visitor->before, fromHere, [&](const QUrl &site) {
        return what == Past::Closed || ownPages.answers()->mayShow(site) == SiteAnswer::Opens;
    });
}

void PageView::Private::goBack(Past what)
{
    const int steps = stepsBack(what);
    if (steps == 0)
        return;
    leave();
    setPendingAddress({});
    if (steps == 1)
        browser->GoBack();
    else
        transport->history()->back(steps);
}

// Not from inside of Alloy's own work on the page.
void PageView::Private::showClosed(const QUrl &site)
{
    const auto go = [this, site, choice = navigation] {
        if (!browser || choice != navigation)
            return;
        setPendingAddress(site);
        setPage(true, hasPage);
        ownPages.setWayBack(stepsBack(Past::Refused, true) > 0);
        navigate(OwnPages::closedAddress(site));
    };
    QMetaObject::invokeMethod(q, go, Qt::QueuedConnection);
}

// A link to a file doesn't go to its address. When nothing may come from there, the view says
// why.
bool PageView::Private::mayFetch(const QUrl &file)
{
    if (ownPages.answers()->mayShow(file) == SiteAnswer::Opens)
        return true;
    showClosed(file);
    return false;
}

// Whether the page that is there is not what the lists of sites say now. Only the page itself can
// be the reason to stay: it is told that it is left.
bool PageView::Private::isWrongPage() const
{
    return ownPages.answers()->mayShow(QUrl(shownAddress)) != ownPages.refusal();
}

// Goes to the same site again, or to Wakaba's page about it.
void PageView::Private::askAgain()
{
    const QUrl site(shownAddress);
    leave();
    if (ownPages.answers()->mayShow(site) == SiteAnswer::Opens) {
        setPendingAddress(site);
        setPage(true, hasPage);
        navigate(site);
    } else {
        showClosed(site);
    }
}

// The lists of sites have changed, or this page was on its way when they did.
void PageView::Private::checkSites()
{
    if (!browser || closeQuestion.asking() || closingTime.isActive())
        return;
    const QUrl next = ownPages.underWay();
    if (ownPages.answers()->mayShow(next) != SiteAnswer::Opens) {
        leave();
        showClosed(next);
    } else if (hasPage && !stopped && !shownAddress.isEmpty() && next.isEmpty() && isWrongPage()) {
        askAgain();
    }
}

// Whether the page is the answer to a form. Alloy doesn't send one again by itself.
bool PageView::Private::hasSentForm() const
{
    const auto entry = browser->GetHost()->GetVisibleNavigationEntry();
    return entry && entry->HasPostData();
}

// The kid goes somewhere else, whatever is on its way. What the page asks doesn't hold that
// up; the engine shows no new page while a question is open.
void PageView::Private::leave()
{
    goneOn = true;
    pendingInput.clear();
    transport->history()->cancel();
    ++navigation;
    dialogs.leave();
    target.close();
    files.cancel();
    setStopped(false);
    ownPages.cancel();
}

void PageView::Private::close()
{
    const auto closing = browser;
    const auto closingClient = client;
    if (closingClient)
        closingClient->release();
    // All callbacks still have their owners, but none can reopen or veto this page.
    // Keep the transport until the waiting script has been ended, before its cancellation.
    dialogs.end();
    target.close();
    files.cancel();
    search.end();
    fullScreen.leave();
    release();
    if (closing)
        closingClient->close(closing);
}

void PageView::Private::release()
{
    if (client)
        client->release();
    client = nullptr;
    browser = nullptr;
    closingTime.stop();
    transport->disconnect();
}

// Leaves nothing of the last page behind in the item.
void PageView::Private::clear()
{
    pendingInput.clear();
    textSelection = CefRange::InvalidRange();
    lastSelection = CefRange::InvalidRange();
    compositionRange = CefRange::InvalidRange();
    frames.clear();
    q->unsetCursor();
    setTakesText(false);
    q->update();
}

// The page is gone, and with it everything that was known about it.
void PageView::Private::forget(bool requested)
{
    closingTime.stop();
    const bool wasAsking = closeQuestion.asking();
    const QString answer = closeQuestion.request();
    closeQuestion.cancel();
    owesAnswer = false;
    release();
    clear();
    endRequests();
    ownPages.reset();
    processGone = false;
    firstPage.clear();
    shownAddress.clear();
    title.clear();
    loading = {};
    setPage(false, false);
    emit q->shownAddressChanged();
    emit q->titleChanged();
    emit q->loadingChanged();
    emit q->closed(requested);
    // It closed itself, or lost its context, while it was asked.
    if (wasAsking)
        emit q->mayClose(answer);
}

// Nobody waits for these answers any more.
void PageView::Private::endRequests()
{
    dialogs.pageStarted();
    target.forget();
    files.cancel();
    search.end();
    fullScreen.leave();
}

void PageView::Private::closeAnyway()
{
    // While the user is being asked, there is no hurry.
    if (dialogs.kind() != PageDialogs::Kind::None) {
        closingTime.start(closingPatience);
    } else if (closeQuestion.asking()) {
        if (!closeQuestion.mayTimeOut())
            return;
        owesAnswer = true;
        answerMayClose();
    } else if (browser) {
        closeAtOnce(browser);
    }
}

void PageView::Private::startClosing()
{
    dialogs.leave(true);
    target.close();
    files.cancel();
    closingTime.start(closingPatience);
}

void PageView::Private::answerMayClose()
{
    closingTime.stop();
    closeQuestion.answer();
    goneOn = false;
    // Not from inside of Alloy's own work.
    QMetaObject::invokeMethod(
            q,
            [this, serial = closeQuestion.serial(), answer = closeQuestion.request()] {
                if (!retired && closeQuestion.takeAnswer(serial))
                    emit q->mayClose(answer);
            },
            Qt::QueuedConnection);
}

void PageView::Private::askQuestion(quint64 serial)
{
    if (retired || !browser || !closeQuestion.asking() || !closeQuestion.current(serial)
        || dialogs.kind() == PageDialogs::Kind::Close)
        return;
    // Going there ends what is on its way. The kid can go there again from a page, but would
    // stay with nothing in a new tab.
    if (!hasPage)
        firstPage = wanted;
    browser->GetMainFrame()->LoadURL(nowhere(serial).toEncoded().toStdString());
}

// The time goes on from the first one, so a page that keeps sending itself elsewhere can't
// keep its window open.
void PageView::Private::askNextDocument()
{
    dialogs.leave(true);
    if (!closingTime.isActive())
        closingTime.start(closingPatience);
    // Not from inside of Alloy's own work.
    QMetaObject::invokeMethod(
            q, [this, serial = closeQuestion.serial()] { askQuestion(serial); },
            Qt::QueuedConnection);
}

void PageView::Private::repeatQuestion(quint64 serial)
{
    if (!closeQuestion.takeRetry(serial))
        return;
    closingTime.start(closingPatience);
    askQuestion(serial);
}

void PageView::Private::refuseQuestion()
{
    closingTime.stop();
    dialogs.stay();
    owesAnswer = false;
    if (browser)
        browser->StopLoad();
    endLoading();
    QMetaObject::invokeMethod(
            q,
            [this, serial = closeQuestion.serial(), answer = closeQuestion.request()] {
                if (!retired && closeQuestion.current(serial))
                    emit q->closeRefused(answer);
            },
            Qt::QueuedConnection);
}

void PageView::Private::checkFocus()
{
    if (browser && !target.isActive() && !q->hasActiveFocus())
        browser->GetHost()->SetFocus(false);
}

bool PageView::Private::isShown() const
{
    const QQuickWindow *window = q->window();
    return window && (q->isVisible() || awake) && window->isVisible()
            && window->visibility() != QWindow::Minimized;
}

void PageView::Private::updateHidden()
{
    if (browser)
        browser->GetHost()->WasHidden(!isShown());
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
    if (stopped) {
        clear();
        endRequests();
    }
    emit q->stoppedChanged();
    updateEmpty();
}

void PageView::Private::stopTrying()
{
    // The kid may have gone somewhere else already.
    if (browser && stopped)
        browser->StopLoad();
}

void PageView::Private::setTakesText(bool value)
{
    if (takesText == value)
        return;
    takesText = value;
    pendingInput.clear();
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

void PageView::Private::enterText(const QString &text, const CefRange &replacement)
{
    host()->ImeCommitText(text.toStdU16String(), replacement, 0);
    textSelection = CefRange::InvalidRange();
    composing = false;
    compositionRange = CefRange::InvalidRange();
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
    if (d->retired || d->context == context || d->client)
        return;
    if (d->context)
        d->context->disconnect(this);
    d->context = context;
    if (context) {
        connect(context, &BrowsingContext::readyChanged, this, [this] { d->openWhenPossible(); });
        connect(context, &BrowsingContext::sitesChanged, this, [this] { d->checkSites(); });
        // Its pages are closed with it. One that Alloy was still opening never says so.
        connect(context, &QObject::destroyed, this, [this] { d->forget(); });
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
    if (d->retired || d->address == address)
        return;
    d->address = address;
    emit addressChanged();
    d->go(address);
}

void PageView::open(const QUrl &address, const QUrl &otherwise)
{
    if (d->retired)
        return;
    if (std::exchange(d->address, address) != address)
        emit addressChanged();
    d->go(address, otherwise);
}

void PageView::adopt(const PopupRequest &request)
{
    if (d->retired || d->client || !request.native || !d->context || !d->context->isReady())
        return;
    const BrowsingContext::Native &native = d->context->native();
    d->makeClient();
    native.pages->creating();
    request.native->client = d->client;
    // Even an empty one, which the other page can write into.
    d->setPage(false, true);
}

void PageView::showNotAnAddress()
{
    if (d->retired)
        return;
    d->go(OwnPages::notAnAddress());
}

DownloadList *PageView::downloads() const
{
    return d->downloads;
}

void PageView::setDownloads(DownloadList *downloads)
{
    if (d->downloads == downloads)
        return;
    d->downloads = downloads;
    if (d->client)
        d->client->setDownloads(downloads);
    emit downloadsChanged();
}

bool PageView::isEmpty() const
{
    return d->empty;
}

bool PageView::isStopped() const
{
    return d->stopped;
}

void PageView::reload()
{
    if (!d->browser) {
        if (!d->client)
            d->go(d->address, d->otherwise);
        return;
    }
    // Stop can cancel the first held navigation before there is an entry to reload.
    if (!d->hasPage && !d->wanted.isEmpty()) {
        d->go(d->wanted, d->otherwise);
        return;
    }
    d->leave();
    d->setPendingAddress({});
    d->browser->GetHost()->SetFocus(hasActiveFocus());
    if (d->isWrongPage() || d->ownPages.refusal() != SiteAnswer::Opens)
        d->askAgain();
    else
        d->browser->Reload();
}

void PageView::stop()
{
    if (!d->browser) {
        // Retain address for Reload, but no future context/creation callback may start it.
        if (d->hasPage)
            return;
        d->wanted.clear();
        d->release();
        d->setPage(false, false);
        return;
    }
    // Wakaba's own page is not worth stopping, and what it is about is gone.
    if (d->browser && !d->ownPages.isComing()) {
        d->browser->StopLoad();
        d->endLoading();
    }
}

void PageView::setZoom(double zoom)
{
    // Alloy counts in steps of 20 percent.
    if (d->browser)
        d->browser->GetHost()->SetZoomLevel(std::log(zoom) / std::log(1.2));
}

void PageView::goBack()
{
    if (!d->browser || !canGoBack())
        return;
    // Before Wakaba's page can be the site itself, and before the site that page.
    d->goBack(d->pastHere());
}

void PageView::goForward()
{
    if (!d->browser || !canGoForward())
        return;
    d->leave();
    d->setPendingAddress({});
    d->browser->GoForward();
}

bool PageView::requestClose()
{
    if (!d->browser)
        return false;
    // Asked again while the page still thinks about it, or while the user does.
    if (d->closingTime.isActive() || d->dialogs.kind() == PageDialogs::Kind::Close)
        return true;
    d->startClosing();
    // A page that has nothing to say is gone at once.
    d->browser->GetHost()->CloseBrowser(false);
    return d->browser != nullptr;
}

void PageView::askToClose(const QString &question)
{
    if (d->closingTime.isActive() || d->dialogs.kind() == PageDialogs::Kind::Close)
        return;
    d->closeQuestion.begin(question);
    if (!d->browser) {
        // Also when its first page is still to come.
        d->closeQuestion.finish();
        d->goneOn = false;
        emit mayClose(question);
        return;
    }
    d->startClosing();
    // Closing can't be taken back once the page has agreed: it is told that it ends. So it
    // is asked about going somewhere, and then doesn't go. See mayGo.
    d->askQuestion(d->closeQuestion.serial());
}

void PageView::stay()
{
    // Its answer would come at the wrong time now.
    const bool wasAsking = d->closeQuestion.asking();
    d->closeQuestion.cancel();
    const bool owes = std::exchange(d->owesAnswer, false);
    if ((wasAsking || owes) && d->browser) {
        d->browser->StopLoad();
        d->endLoading();
    }
    d->closingTime.stop();
    d->dialogs.stay();
    if (d->dialogs.kind() == PageDialogs::Kind::Close)
        d->dialogs.dismiss();
    if (const QUrl first = std::exchange(d->firstPage, {}); !first.isEmpty() && !d->hasPage)
        d->go(first, d->otherwise);
}

void PageView::retire()
{
    if (std::exchange(d->retired, true))
        return;
    d->closeQuestion.cancel();
    if (d->context)
        d->context->disconnect(this);
    d->close();
    d->context = nullptr;
    d->wanted.clear();
    d->otherwise.clear();
    d->loadedAddress.clear();
    d->address.clear();
    d->forget();
    emit contextChanged();
    emit addressChanged();
}

bool PageView::hasGoneOn() const
{
    return d->goneOn;
}

bool PageView::isAwake() const
{
    return d->awake;
}

void PageView::setAwake(bool awake)
{
    if (d->awake == awake)
        return;
    d->awake = awake;
    emit awakeChanged();
    d->updateHidden();
}

bool PageView::isMouseHeld() const
{
    return d->mouseHeld;
}

void PageView::setMouseHeld(bool held)
{
    if (d->mouseHeld == held)
        return;
    d->mouseHeld = held;
    emit mouseHeldChanged();
    if (const auto movement = std::exchange(d->heldMovement, std::nullopt); movement && !held)
        d->moveMouse(movement->position, movement->modifiers, Qt::NoButton);
}

void PageView::forgetMovement()
{
    d->heldMovement.reset();
    d->mouseForgotten = true;
}

QString PageView::shownAddress() const
{
    return d->shownAddress;
}

QString PageView::pendingAddress() const
{
    return d->pendingAddress;
}

bool PageView::isOwnPage() const
{
    return d->ownPages.isShown();
}

bool PageView::isEngineMessage() const
{
    return d->ownPages.isEngineMessage();
}

QString PageView::title() const
{
    return d->title;
}

bool PageView::isLoading() const
{
    return d->expecting || d->loading.loading;
}

bool PageView::canGoBack() const
{
    return d->loading.canGoBack;
}

bool PageView::canGoForward() const
{
    return d->loading.canGoForward;
}

PageDialogs *PageView::dialogs() const
{
    return &d->dialogs;
}

PageTarget *PageView::target() const
{
    return &d->target;
}

FileRequest *PageView::files() const
{
    return &d->files;
}

PageSearch *PageView::search() const
{
    return &d->search;
}

PageFullScreen *PageView::fullScreen() const
{
    return &d->fullScreen;
}

std::shared_ptr<ProtocolTransport> PageView::transport() const
{
    return d->transport;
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
        // Another tab, another place, or something of Wakaba lies over it.
        if (!data.boolValue)
            d->fullScreen.leave();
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
    emit touched();
    forceActiveFocus(Qt::MouseFocusReason);
    const auto button = mouseButton(event->button());
    const auto page = d->host();
    if (!button || !page) {
        event->ignore();
        return;
    }
    // Dragging selects text or moves something in the page. A small window, which scrolls as a
    // whole, must not take that for its own. Qt forgets this with every release.
    setKeepMouseGrab(true);
    d->mayOpenAnother = true;
    d->fullScreen.noteUse();
    // What still waits was meant for the place where the caret is now.
    d->pendingInput.clear();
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

// The mouse may jump right to where it stays.
void PageView::hoverEnterEvent(QHoverEvent *event)
{
    hoverMoveEvent(event);
}

void PageView::hoverMoveEvent(QHoverEvent *event)
{
    // Qt tells the same place again after every new picture, even if nobody touches the
    // mouse. To Alloy that would be use, and a profile would never lock by itself while
    // a text cursor blinks. Nor does the user touch the page then.
    if (std::exchange(d->lastHover, event->position()) == event->position())
        return;
    // Nor when something that was above the page is gone, like a menu. Qt then tells where the
    // mouse is without a time, because it didn't move.
    if (d->mouseForgotten && event->timestamp() == 0)
        return;
    d->mouseForgotten = false;
    emit touched();
    emit mouseMoving(event->scenePosition());
    if (d->mouseHeld)
        d->heldMovement = {event->position(), event->modifiers()};
    else
        d->moveMouse(event->position(), event->modifiers(), Qt::NoButton);
}

void PageView::hoverLeaveEvent(QHoverEvent *event)
{
    d->lastHover.reset();
    d->heldMovement.reset();
    d->moveMouse(event->position(), event->modifiers(), Qt::NoButton, true);
}

void PageView::wheelEvent(QWheelEvent *event)
{
    emit touched();
    const auto step = wheelStep(*event);
    const auto page = d->host();
    if (step && page)
        page->SendMouseWheelEvent(step->event, step->delta.x(), step->delta.y());
}

void PageView::keyPressEvent(QKeyEvent *event)
{
    emit touched();
    // The page gets it, too: it may have something of its own to close.
    if (event->key() == Qt::Key_Escape && isLoading())
        stop();
    if (!event->isAutoRepeat()) {
        d->mayOpenAnother = true;
        d->fullScreen.noteUse();
    }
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
    d->pendingInput.append(composition(*event));
    d->sendPendingInput();
    event->accept();
}

// Whether anything could be sent.
bool PageView::Private::sendPendingInput()
{
    const auto page = host();
    if (!page)
        return false;
    bool sent = false;
    while (const auto ready = pendingInput.take(textSelection, compositionRange, composing)) {
        sent = true;
        const auto &input = ready->input;
        CefRange cursor = CefRange::InvalidRange();
        if (!input.commit.isEmpty() || input.replacementLength != 0) {
            if (ready->edits.removal != CefRange::InvalidRange())
                enterText({}, ready->edits.removal);
            enterText(input.commit, ready->edits.replacement);
            cursor = ready->edits.cursor;
        }
        if (!input.preedit.isEmpty() || cursor != CefRange::InvalidRange()) {
            page->ImeSetComposition(input.preedit.toStdU16String(), input.underlines, cursor,
                                    input.selection);
            composing = !input.preedit.isEmpty();
            compositionRange = CefRange::InvalidRange();
        } else if (composing) {
            page->ImeCancelComposition();
            composing = false;
            compositionRange = CefRange::InvalidRange();
        }
    }
    if (pendingInput.isEmpty())
        caretTime.stop();
    else if (sent || !caretTime.isActive())
        caretTime.start(caretPatience);
    return sent;
}

// The page may have refused what was entered. The caret is where it was then. What can't be
// placed even so is given up, for the sake of all that comes after it.
void PageView::Private::stopWaitingForCaret()
{
    if (pendingInput.isEmpty())
        return;
    if (textSelection == CefRange::InvalidRange())
        textSelection = lastSelection;
    if (sendPendingInput())
        return;
    pendingInput.dropFirst();
    sendPendingInput();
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
    // A menu over the page belongs to it: the page keeps its caret and its selection, and
    // the engine would end its menu.
    if (event->reason() == Qt::PopupFocusReason)
        return;
    if (const auto page = d->host())
        page->SetFocus(false);
}

} // namespace wakaba
