// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pageclient.h"

#include "inputmapping.h"
#include "openpages.h"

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

} // namespace

PageClient::PageClient(Callbacks callbacks, Handlers handlers, OpenPages *pages)
    : m_callbacks(std::move(callbacks)), m_handlers(std::move(handlers)), m_pages(pages)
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

void PageClient::OnLoadStart(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                             TransitionType)
{
    if (!frame->IsMain())
        return;
    // It was on its way when the last page was closed.
    if (m_released)
        closeAtOnce(browser);
    else
        m_callbacks.pageStarted();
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

bool PageClient::OnBeforeBrowse(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame,
                                CefRefPtr<CefRequest> request, bool userGesture, bool isRedirect)
{
    if (!m_released && userGesture && !isRedirect && frame->IsMain())
        m_callbacks.linkFollowed(toQString(request->GetURL()));
    return false;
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
