// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pageclient.h"

#include "inputmapping.h"
#include "openpages.h"
#include "pagehandlers.h"
#include "popuprequest_p.h"
#include "siterequests.h"

#include "include/base/cef_callback.h"
#include "include/wrapper/cef_closure_task.h"

namespace wakaba {

namespace {

QRect toQRect(const CefRect &rect)
{
    return {rect.x, rect.y, rect.width, rect.height};
}

QString toQString(const CefString &text)
{
    return QString::fromStdU16String(text.ToString16());
}

OwnPages::Source sourceOf(CefRequest::TransitionType transition, bool isRedirect)
{
    if (isRedirect)
        return OwnPages::Source::Redirect;
    const bool isAskedFor = transition & (TT_DIRECT_LOAD_FLAG | TT_FORWARD_BACK_FLAG);
    const bool isReload = (transition & TT_SOURCE_MASK) == TT_RELOAD;
    return isAskedFor || isReload ? OwnPages::Source::Wakaba : OwnPages::Source::Page;
}

bool isInBackground(cef_window_open_disposition_t disposition)
{
    return disposition == CEF_WOD_NEW_BACKGROUND_TAB;
}

// The others are about saving, or about windows Wakaba doesn't have.
bool isAnotherPage(cef_window_open_disposition_t disposition)
{
    switch (disposition) {
    case CEF_WOD_SINGLETON_TAB:
    case CEF_WOD_NEW_FOREGROUND_TAB:
    case CEF_WOD_NEW_BACKGROUND_TAB:
    case CEF_WOD_NEW_POPUP:
    case CEF_WOD_NEW_WINDOW:
        return true;
    default:
        return false;
    }
}

} // namespace

PageClient::PageClient(Callbacks callbacks, Handlers handlers, OpenPages *pages,
                       CefRefPtr<OwnPageAnswers> answers)
    : m_callbacks(std::move(callbacks)),
      m_handlers(std::move(handlers)),
      m_pages(pages),
      m_answers(std::move(answers))
{
}

void PageClient::release()
{
    // The callbacks stay: this can be called from inside one of them.
    m_released = true;
    // What the page asks from now on is nobody's business any more.
    m_handlers = {handlerFor(static_cast<PageDialogs *>(nullptr)),
                  handlerFor(static_cast<PageTarget *>(nullptr)),
                  handlerFor(static_cast<FileRequest *>(nullptr))};
}

void PageClient::close(CefRefPtr<CefBrowser> browser)
{
    m_downloads.closeForNew();
    // Once told to close, Alloy can't be made to wait.
    m_keptForDownload = m_downloads.needPage();
    if (m_keptForDownload)
        endPage(browser);
    else
        // The view is gone, so there is nobody left to ask.
        closeAtOnce(browser);
}

void PageClient::endPage(CefRefPtr<CefBrowser> browser)
{
    browser->GetHost()->WasHidden(true);
    browser->GetHost()->SetAudioMuted(true);
    // Ends its scripts and connections, but not a download.
    browser->GetMainFrame()->LoadURL("about:blank");
}

void PageClient::setDownloads(DownloadList *list)
{
    m_downloads.setList(list);
}

void PageClient::startOver()
{
    m_downloads.startOver();
}

void PageClient::OnAddressChange(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame,
                                 const CefString &url)
{
    if (!m_released && frame->IsMain())
        m_callbacks.addressChanged(toQString(url));
}

void PageClient::OnTitleChange(CefRefPtr<CefBrowser>, const CefString &title)
{
    if (!m_released)
        m_callbacks.titleChanged(toQString(title));
}

// Handled means Alloy doesn't log it.
bool PageClient::OnConsoleMessage(CefRefPtr<CefBrowser>, cef_log_severity_t, const CefString &,
                                  const CefString &, int)
{
    return true;
}

bool PageClient::OnCursorChange(CefRefPtr<CefBrowser>, CefCursorHandle, cef_cursor_type_t type,
                                const CefCursorInfo &custom)
{
    if (!m_released)
        m_callbacks.cursorChanged(cursor(type, custom));
    return true;
}

bool PageClient::CanDownload(CefRefPtr<CefBrowser>, const CefString &url, const CefString &)
{
    return mayDownload() && m_callbacks.mayFetch(QUrl(toQString(url)));
}

bool PageClient::mayDownload() const
{
    return !m_released && m_downloads.canAsk() && m_callbacks.inUse();
}

bool PageClient::OnBeforeDownload(CefRefPtr<CefBrowser>, CefRefPtr<CefDownloadItem> item,
                                  const CefString &suggestedName,
                                  CefRefPtr<CefBeforeDownloadCallback> callback)
{
    // It can come from somewhere else than the link said.
    if (!m_released && !m_callbacks.mayFetch(QUrl(toQString(item->GetURL()))))
        return false;
    return m_downloads.begin(item, toQString(suggestedName), callback);
}

void PageClient::OnDownloadUpdated(CefRefPtr<CefBrowser> browser, CefRefPtr<CefDownloadItem> item,
                                   CefRefPtr<CefDownloadItemCallback> callback)
{
    m_downloads.update(item, callback);
    if (m_keptForDownload && !m_downloads.needPage()) {
        m_keptForDownload = false;
        // Not from inside of Alloy's own work on the download.
        CefPostTask(TID_UI,
                    base::BindOnce(&CefBrowserHost::CloseBrowser, browser->GetHost(), false));
    }
}

// True cancels it.
bool PageClient::OnBeforePopup(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, int popupId,
                               const CefString &url, const CefString &,
                               cef_window_open_disposition_t disposition, bool userGesture,
                               const CefPopupFeatures &features, CefWindowInfo &window,
                               CefRefPtr<CefClient> &client, CefBrowserSettings &,
                               CefRefPtr<CefDictionaryValue> &, bool *)
{
    if (m_released)
        return true;
    std::erase_if(m_popups, [](const auto &popup) { return popup.second->m_created; });

    PopupRequest::Native native;
    PopupRequest request{
            .address = QUrl(toQString(url)),
            .byUser = userGesture,
            .sized = features.widthSet || features.heightSet,
            .background = isInBackground(disposition),
            .native = &native,
    };
    m_callbacks.popupAsked(request);
    if (!native.client)
        return true;
    client = native.client;
    // Otherwise Alloy opens a window of its own.
    window.SetAsWindowless(0);
    m_popups.emplace(popupId, native.client);
    return false;
}

void PageClient::OnBeforePopupAborted(CefRefPtr<CefBrowser>, int popupId)
{
    const auto popup = m_popups.find(popupId);
    if (popup == m_popups.end())
        return;
    const CefRefPtr<PageClient> client = popup->second;
    m_popups.erase(popup);
    client->notCreated();
}

void PageClient::notCreated()
{
    m_pages->notCreated();
    if (!m_released)
        m_callbacks.closed(false);
}

void PageClient::OnAfterCreated(CefRefPtr<CefBrowser> browser)
{
    m_created = true;
    m_pages->created(browser);
    if (m_released)
        closeAtOnce(browser);
    else
        m_callbacks.created(browser);
}

// Asked when a page closes itself, too.
bool PageClient::DoClose(CefRefPtr<CefBrowser> browser)
{
    m_closeRequested = true;
    // Alloy may be told more than once to close a page.
    if (m_keptForDownload)
        return !m_pages->isClosingNow();
    if (m_released || !m_downloads.needPage())
        return false;
    m_callbacks.closed(true);
    release();
    m_keptForDownload = true;
    // Not while the page is still running the script that closes it.
    CefPostTask(TID_UI, base::BindOnce(&PageClient::endPage, CefRefPtr<PageClient>(this), browser));
    return true;
}

void PageClient::OnBeforeClose(CefRefPtr<CefBrowser> browser)
{
    m_downloads.pageGone();
    m_pages->closed(browser);
    if (!m_released)
        m_callbacks.closed(m_closeRequested);
}

void PageClient::OnLoadingStateChange(CefRefPtr<CefBrowser>, bool loading, bool canGoBack,
                                      bool canGoForward)
{
    if (!m_released)
        m_callbacks.loadingChanged({loading, canGoBack, canGoForward});
}

void PageClient::OnLoadStart(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                             TransitionType)
{
    forgetOldRefusal(browser->GetHost()->GetRequestContext(), frame->GetURL());
    if (!frame->IsMain())
        return;
    if (!m_released)
        m_callbacks.arrived(toQString(frame->GetURL()));
    // It was on its way when the last page was closed.
    else if (!m_keptForDownload)
        closeAtOnce(browser);
}

void PageClient::OnLoadError(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame, ErrorCode problem,
                             const CefString &, const CefString &url)
{
    if (!m_released && frame->IsMain())
        m_callbacks.failed(problem, QUrl(toQString(url)));
}

// Nobody is asked about permissions yet, and unanswered they aren't given. One is not
// needed: more than one download at a time. The user is asked about each of them anyway.
bool PageClient::OnShowPermissionPrompt(CefRefPtr<CefBrowser>, uint64_t, const CefString &,
                                        uint32_t permissions,
                                        CefRefPtr<CefPermissionPromptCallback> callback)
{
    if (permissions != CEF_PERMISSION_TYPE_MULTIPLE_DOWNLOADS || !mayDownload())
        return false;
    callback->Continue(CEF_PERMISSION_RESULT_ACCEPT);
    return true;
}

void PageClient::GetViewRect(CefRefPtr<CefBrowser>, CefRect &rect)
{
    if (!m_released)
        m_lastSize = m_callbacks.viewSize();
    rect = CefRect(0, 0, m_lastSize.width(), m_lastSize.height());
}

bool PageClient::GetScreenInfo(CefRefPtr<CefBrowser>, CefScreenInfo &info)
{
    if (!m_released) {
        m_lastSize = m_callbacks.viewSize();
        m_lastScale = m_callbacks.scale();
    }
    info.device_scale_factor = float(m_lastScale);
    info.depth = 24;
    info.depth_per_component = 8;
    // Page menus stay inside the screen, and only the view can show them.
    info.rect = CefRect(0, 0, m_lastSize.width(), m_lastSize.height());
    info.available_rect = info.rect;
    return true;
}

void PageClient::OnPopupShow(CefRefPtr<CefBrowser>, bool show)
{
    if (!m_released && !show)
        m_callbacks.menuHidden();
}

void PageClient::OnPopupSize(CefRefPtr<CefBrowser>, const CefRect &rect)
{
    if (!m_released)
        m_callbacks.menuMoved(toQRect(rect));
}

void PageClient::OnPaint(CefRefPtr<CefBrowser>, PaintElementType type, const RectList &,
                         const void *pixels, int width, int height)
{
    if (m_released)
        return;
    if (type == PET_POPUP)
        m_callbacks.menuPainted(pixels, QSize(width, height));
    else
        m_callbacks.pagePainted(pixels, QSize(width, height));
}

void PageClient::OnImeCompositionRangeChanged(CefRefPtr<CefBrowser>, const CefRange &range,
                                              const RectList &characters)
{
    if (!m_released && m_callbacks.compositionChanged)
        m_callbacks.compositionChanged(range);
    if (!m_released && !characters.empty())
        m_callbacks.compositionMoved(toQRect(characters.back()));
}

void PageClient::OnTextSelectionChanged(CefRefPtr<CefBrowser>, const CefString &,
                                        const CefRange &range)
{
    if (!m_released && m_callbacks.selectionChanged)
        m_callbacks.selectionChanged(range);
}

void PageClient::OnVirtualKeyboardRequested(CefRefPtr<CefBrowser>, TextInputMode mode)
{
    if (!m_released)
        m_callbacks.textInputChanged(mode != CEF_TEXT_INPUT_MODE_NONE);
}

// True cancels it.
bool PageClient::OnBeforeBrowse(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame,
                                CefRefPtr<CefRequest> request, bool userGesture, bool isRedirect)
{
    // Downloads can keep a released browser alive. Only its internal teardown
    // navigation is still allowed; it no longer has a user to approve another one.
    if (m_released)
        return toQString(request->GetURL()) != u"about:blank";
    if (!frame->IsMain())
        return false;
    const QUrl address(toQString(request->GetURL()));
    if (!m_callbacks.mayGo(address, sourceOf(request->GetTransitionType(), isRedirect)))
        return true;
    if (userGesture && !isRedirect)
        m_callbacks.linkFollowed(address);
    return false;
}

CefRefPtr<CefResourceRequestHandler>
PageClient::GetResourceRequestHandler(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame,
                                      CefRefPtr<CefRequest> request, bool isNavigation, bool,
                                      const CefString &initiator, bool &disableDefault)
{
    const QUrl address(toQString(request->GetURL()));
    if (StartPage::isNear(address)) {
        // Its origin is its own, and so has no name.
        const bool isOfPage = frame && frame->IsMain() && toQString(initiator) == u"null";
        return m_answers->startPageHandler(address,
                                           request->GetResourceType() == RT_MAIN_FRAME
                                                   ? StartPage::Asker::View
                                                   : isOfPage ? StartPage::Asker::Page
                                                              : StartPage::Asker::Other);
    }
    // Alloy doesn't call it a navigation when the kid comes back to one of Wakaba's own pages.
    const bool isPage = request->GetResourceType() == RT_MAIN_FRAME
            && (isNavigation || OwnPages::isOwnAddress(address));
    return isPage ? m_answers->handlerFor(address)
                  : partHandler(m_answers->sites(), request, disableDefault);
}

// Links opened with Ctrl, Shift or the middle button. True cancels it here.
bool PageClient::OnOpenURLFromTab(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, const CefString &url,
                                  cef_window_open_disposition_t disposition, bool userGesture)
{
    if (disposition == CEF_WOD_CURRENT_TAB)
        return false;
    if (m_released || !isAnotherPage(disposition))
        return true;
    PopupRequest request{
            .address = QUrl(toQString(url)),
            .byUser = userGesture,
            .background = isInBackground(disposition),
    };
    m_callbacks.popupAsked(request);
    return true;
}

void PageClient::OnRenderProcessTerminated(CefRefPtr<CefBrowser>, TerminationStatus, int,
                                           const CefString &)
{
    if (!m_released)
        m_callbacks.processGone();
}

} // namespace wakaba
