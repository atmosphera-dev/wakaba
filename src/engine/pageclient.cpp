// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pageclient.h"

#include "inputmapping.h"
#include "openpages.h"
#include "pagehandlers.h"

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
        browser->GetHost()->CloseBrowser(false);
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

bool PageClient::CanDownload(CefRefPtr<CefBrowser>, const CefString &, const CefString &)
{
    return mayDownload();
}

bool PageClient::mayDownload() const
{
    return !m_released && m_downloads.canAsk() && m_callbacks.inUse();
}

bool PageClient::OnBeforeDownload(CefRefPtr<CefBrowser>, CefRefPtr<CefDownloadItem> item,
                                  const CefString &suggestedName,
                                  CefRefPtr<CefBeforeDownloadCallback> callback)
{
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

bool PageClient::OnBeforePopup(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, int, const CefString &,
                               const CefString &, cef_window_open_disposition_t, bool,
                               const CefPopupFeatures &, CefWindowInfo &, CefRefPtr<CefClient> &,
                               CefBrowserSettings &, CefRefPtr<CefDictionaryValue> &, bool *)
{
    return true;
}

void PageClient::OnAfterCreated(CefRefPtr<CefBrowser> browser)
{
    m_pages->created(browser);
    if (m_released)
        browser->GetHost()->CloseBrowser(false);
    else
        m_callbacks.created(browser);
}

// Asked when a page closes itself, too.
bool PageClient::DoClose(CefRefPtr<CefBrowser> browser)
{
    // Alloy may be told more than once to close a page.
    if (m_keptForDownload)
        return !m_pages->isClosingNow();
    if (m_released || !m_downloads.needPage())
        return false;
    m_callbacks.closed();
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
        m_callbacks.closed();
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
    if (!frame->IsMain())
        return;
    if (!m_released)
        m_callbacks.arrived();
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

void PageClient::OnImeCompositionRangeChanged(CefRefPtr<CefBrowser>, const CefRange &,
                                              const RectList &characters)
{
    if (!m_released && !characters.empty())
        m_callbacks.compositionMoved(toQRect(characters.back()));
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
    if (m_released || !frame->IsMain())
        return false;
    const QUrl address(toQString(request->GetURL()));
    if (!m_callbacks.mayGo(address, sourceOf(request->GetTransitionType(), isRedirect)))
        return true;
    if (userGesture && !isRedirect)
        m_callbacks.linkFollowed(address);
    return false;
}

CefRefPtr<CefResourceRequestHandler>
PageClient::GetResourceRequestHandler(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
                                      CefRefPtr<CefRequest> request, bool isNavigation, bool,
                                      const CefString &, bool &)
{
    if (!isNavigation || request->GetResourceType() != RT_MAIN_FRAME)
        return nullptr;
    return m_answers->handlerFor(QUrl(toQString(request->GetURL())));
}

// Links opened with Ctrl or the middle button, which would need a tab.
bool PageClient::OnOpenURLFromTab(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, const CefString &,
                                  cef_window_open_disposition_t disposition, bool)
{
    return disposition != CEF_WOD_CURRENT_TAB;
}

void PageClient::OnRenderProcessTerminated(CefRefPtr<CefBrowser>, TerminationStatus, int,
                                           const CefString &)
{
    if (!m_released)
        m_callbacks.processGone();
}

} // namespace wakaba
