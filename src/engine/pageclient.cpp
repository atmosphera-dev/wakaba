// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pageclient.h"

#include "inputmapping.h"
#include "openpages.h"
#include "popuprequest_p.h"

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

PageClient::PageClient(Callbacks callbacks, OpenPages *pages, CefRefPtr<OwnPageAnswers> answers)
    : m_callbacks(std::move(callbacks)), m_pages(pages), m_answers(std::move(answers))
{
}

void PageClient::release()
{
    // The callbacks stay: this can be called from inside one of them.
    m_released = true;
}

// An empty menu isn't shown. This also removes the engine's own "View page
// source", which writes the page to /tmp.
void PageClient::OnBeforeContextMenu(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
                                     CefRefPtr<CefContextMenuParams>, CefRefPtr<CefMenuModel> model)
{
    model->Clear();
}

bool PageClient::OnFileDialog(CefRefPtr<CefBrowser>, FileDialogMode, const CefString &,
                              const CefString &, const std::vector<CefString> &,
                              const std::vector<CefString> &, const std::vector<CefString> &,
                              CefRefPtr<CefFileDialogCallback> callback)
{
    callback->Cancel();
    return true;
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
    return false;
}

bool PageClient::OnJSDialog(CefRefPtr<CefBrowser>, const CefString &, JSDialogType,
                            const CefString &, const CefString &, CefRefPtr<CefJSDialogCallback>,
                            bool &suppress)
{
    suppress = true;
    return false;
}

bool PageClient::OnBeforeUnloadDialog(CefRefPtr<CefBrowser>, const CefString &, bool,
                                      CefRefPtr<CefJSDialogCallback> callback)
{
    callback->Continue(true, CefString());
    return true;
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
        m_callbacks.closed();
}

void PageClient::OnAfterCreated(CefRefPtr<CefBrowser> browser)
{
    m_created = true;
    m_pages->created(browser);
    if (m_released)
        browser->GetHost()->CloseBrowser(false);
    else
        m_callbacks.created(browser);
}

void PageClient::OnBeforeClose(CefRefPtr<CefBrowser> browser)
{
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

void PageClient::OnLoadStart(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame, TransitionType)
{
    if (!m_released && frame->IsMain())
        m_callbacks.arrived();
}

void PageClient::OnLoadError(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame, ErrorCode problem,
                             const CefString &, const CefString &url)
{
    if (!m_released && frame->IsMain())
        m_callbacks.failed(problem, QUrl(toQString(url)));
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
                                CefRefPtr<CefRequest> request, bool, bool isRedirect)
{
    if (m_released || !frame->IsMain())
        return false;
    return !m_callbacks.mayGo(QUrl(toQString(request->GetURL())),
                              sourceOf(request->GetTransitionType(), isRedirect));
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
