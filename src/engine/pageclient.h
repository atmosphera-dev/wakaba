// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ownpages.h"

#include "include/cef_client.h"

#include <QCursor>
#include <QRect>
#include <QSize>
#include <QString>

#include <functional>
#include <map>

namespace wakaba {

class OpenPages;
struct PopupRequest;

// Answers Alloy's questions about one page and passes on what happens in it.
// Whatever Wakaba doesn't offer yet is refused here.
class PageClient : public CefClient,
                   public CefContextMenuHandler,
                   public CefDialogHandler,
                   public CefDisplayHandler,
                   public CefDownloadHandler,
                   public CefJSDialogHandler,
                   public CefLifeSpanHandler,
                   public CefLoadHandler,
                   public CefRenderHandler,
                   public CefRequestHandler
{
public:
    struct Loading
    {
        bool loading = false;
        bool canGoBack = false;
        bool canGoForward = false;
    };

    // Sizes and areas are in units of the item, pixels in device pixels.
    struct Callbacks
    {
        std::function<QSize()> viewSize;
        std::function<qreal()> scale;
        std::function<void(CefRefPtr<CefBrowser>)> created;
        std::function<void(const void *pixels, const QSize &size)> pagePainted;
        std::function<void(const void *pixels, const QSize &size)> menuPainted;
        std::function<void(const QRect &area)> menuMoved;
        std::function<void()> menuHidden;
        std::function<void(const QCursor &cursor)> cursorChanged;
        std::function<void(bool wanted)> textInputChanged;
        std::function<void(const QRect &area)> compositionMoved;
        std::function<void(const QString &title)> titleChanged;
        std::function<void(const QString &address)> addressChanged;
        std::function<void(const Loading &state)> loadingChanged;
        // These three are about the page itself, not its frames; see OwnPages.
        std::function<bool(const QUrl &address, OwnPages::Source source)> mayGo;
        std::function<void()> arrived;
        std::function<void(cef_errorcode_t problem, const QUrl &address)> failed;
        // The page wants to open another page; see PopupRequest.
        std::function<void(PopupRequest &)> popupAsked;
        std::function<void()> processGone;
        // The page closed itself.
        std::function<void()> closed;
    };

    PageClient(Callbacks callbacks, OpenPages *pages, CefRefPtr<OwnPageAnswers> answers);

    // No callback is called after this. The page itself may live on until Alloy
    // has closed it.
    void release();

    CefRefPtr<CefContextMenuHandler> GetContextMenuHandler() override { return this; }
    CefRefPtr<CefDialogHandler> GetDialogHandler() override { return this; }
    CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
    CefRefPtr<CefDownloadHandler> GetDownloadHandler() override { return this; }
    CefRefPtr<CefJSDialogHandler> GetJSDialogHandler() override { return this; }
    CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
    CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }
    CefRefPtr<CefRenderHandler> GetRenderHandler() override { return this; }
    CefRefPtr<CefRequestHandler> GetRequestHandler() override { return this; }

    void OnBeforeContextMenu(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                             CefRefPtr<CefContextMenuParams> params,
                             CefRefPtr<CefMenuModel> model) override;

    bool OnFileDialog(CefRefPtr<CefBrowser> browser, FileDialogMode mode, const CefString &title,
                      const CefString &defaultPath, const std::vector<CefString> &filters,
                      const std::vector<CefString> &extensions,
                      const std::vector<CefString> &descriptions,
                      CefRefPtr<CefFileDialogCallback> callback) override;

    void OnAddressChange(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                         const CefString &url) override;
    void OnTitleChange(CefRefPtr<CefBrowser> browser, const CefString &title) override;
    bool OnConsoleMessage(CefRefPtr<CefBrowser> browser, cef_log_severity_t level,
                          const CefString &message, const CefString &source, int line) override;
    bool OnCursorChange(CefRefPtr<CefBrowser> browser, CefCursorHandle handle,
                        cef_cursor_type_t type, const CefCursorInfo &custom) override;

    bool CanDownload(CefRefPtr<CefBrowser> browser, const CefString &url,
                     const CefString &method) override;

    bool OnJSDialog(CefRefPtr<CefBrowser> browser, const CefString &origin, JSDialogType type,
                    const CefString &message, const CefString &defaultText,
                    CefRefPtr<CefJSDialogCallback> callback, bool &suppress) override;
    bool OnBeforeUnloadDialog(CefRefPtr<CefBrowser> browser, const CefString &message,
                              bool isReload, CefRefPtr<CefJSDialogCallback> callback) override;

    bool OnBeforePopup(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, int popupId,
                       const CefString &url, const CefString &frameName,
                       cef_window_open_disposition_t disposition, bool userGesture,
                       const CefPopupFeatures &features, CefWindowInfo &windowInfo,
                       CefRefPtr<CefClient> &client, CefBrowserSettings &settings,
                       CefRefPtr<CefDictionaryValue> &extraInfo, bool *noOpener) override;
    void OnBeforePopupAborted(CefRefPtr<CefBrowser> browser, int popupId) override;
    void OnAfterCreated(CefRefPtr<CefBrowser> browser) override;
    void OnBeforeClose(CefRefPtr<CefBrowser> browser) override;

    void OnLoadingStateChange(CefRefPtr<CefBrowser> browser, bool loading, bool canGoBack,
                              bool canGoForward) override;
    void OnLoadStart(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                     TransitionType transition) override;
    void OnLoadError(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, ErrorCode problem,
                     const CefString &text, const CefString &url) override;

    void GetViewRect(CefRefPtr<CefBrowser> browser, CefRect &rect) override;
    bool GetScreenInfo(CefRefPtr<CefBrowser> browser, CefScreenInfo &info) override;
    void OnPopupShow(CefRefPtr<CefBrowser> browser, bool show) override;
    void OnPopupSize(CefRefPtr<CefBrowser> browser, const CefRect &rect) override;
    void OnPaint(CefRefPtr<CefBrowser> browser, PaintElementType type, const RectList &dirty,
                 const void *pixels, int width, int height) override;
    void OnImeCompositionRangeChanged(CefRefPtr<CefBrowser> browser, const CefRange &range,
                                      const RectList &characters) override;
    void OnVirtualKeyboardRequested(CefRefPtr<CefBrowser> browser, TextInputMode mode) override;

    bool OnBeforeBrowse(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                        CefRefPtr<CefRequest> request, bool userGesture, bool isRedirect) override;
    // Called on Alloy's IO thread.
    CefRefPtr<CefResourceRequestHandler>
    GetResourceRequestHandler(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                              CefRefPtr<CefRequest> request, bool isNavigation, bool isDownload,
                              const CefString &initiator, bool &disableDefault) override;
    bool OnOpenURLFromTab(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                          const CefString &url, cef_window_open_disposition_t disposition,
                          bool userGesture) override;
    void OnRenderProcessTerminated(CefRefPtr<CefBrowser> browser, TerminationStatus status,
                                   int errorCode, const CefString &error) override;

private:
    void notCreated();

    Callbacks m_callbacks;
    OpenPages *m_pages;
    const CefRefPtr<OwnPageAnswers> m_answers;
    bool m_released = false;
    bool m_created = false;
    // The popups of this page that Alloy is still creating.
    std::map<int, CefRefPtr<PageClient>> m_popups;
    // Kept so the page can still be laid out while it closes.
    QSize m_lastSize{1, 1};
    qreal m_lastScale = 1;

    IMPLEMENT_REFCOUNTING(PageClient);
};

} // namespace wakaba
