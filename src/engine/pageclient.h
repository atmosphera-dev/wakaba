// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "pagedownloads.h"

#include "include/cef_client.h"

#include <QCursor>
#include <QRect>
#include <QSize>
#include <QString>

#include <functional>

namespace wakaba {

class OpenPages;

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
                   public CefPermissionHandler,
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
        std::function<void()> processGone;
        // Whether the user is on this page. Only then it may offer a download.
        std::function<bool()> inUse;
        // The page closed itself.
        std::function<void()> closed;
    };

    PageClient(Callbacks callbacks, OpenPages *pages);

    // No callback is called after this. The page itself may live on until Alloy
    // has closed it.
    void release();

    // Closes the page after release(). While a download from it goes on, it stays open
    // where nobody sees or hears it.
    void close(CefRefPtr<CefBrowser> browser);

    // Where to ask about downloads; without it they are refused.
    void setDownloads(DownloadList *list);

    CefRefPtr<CefContextMenuHandler> GetContextMenuHandler() override { return this; }
    CefRefPtr<CefDialogHandler> GetDialogHandler() override { return this; }
    CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
    CefRefPtr<CefDownloadHandler> GetDownloadHandler() override { return this; }
    CefRefPtr<CefJSDialogHandler> GetJSDialogHandler() override { return this; }
    CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
    CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }
    CefRefPtr<CefPermissionHandler> GetPermissionHandler() override { return this; }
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
    bool OnBeforeDownload(CefRefPtr<CefBrowser> browser, CefRefPtr<CefDownloadItem> item,
                          const CefString &suggestedName,
                          CefRefPtr<CefBeforeDownloadCallback> callback) override;
    void OnDownloadUpdated(CefRefPtr<CefBrowser> browser, CefRefPtr<CefDownloadItem> item,
                           CefRefPtr<CefDownloadItemCallback> callback) override;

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
    void OnAfterCreated(CefRefPtr<CefBrowser> browser) override;
    bool DoClose(CefRefPtr<CefBrowser> browser) override;
    void OnBeforeClose(CefRefPtr<CefBrowser> browser) override;

    void OnLoadingStateChange(CefRefPtr<CefBrowser> browser, bool loading, bool canGoBack,
                              bool canGoForward) override;

    bool OnShowPermissionPrompt(CefRefPtr<CefBrowser> browser, uint64_t promptId,
                                const CefString &origin, uint32_t permissions,
                                CefRefPtr<CefPermissionPromptCallback> callback) override;

    void GetViewRect(CefRefPtr<CefBrowser> browser, CefRect &rect) override;
    bool GetScreenInfo(CefRefPtr<CefBrowser> browser, CefScreenInfo &info) override;
    void OnPopupShow(CefRefPtr<CefBrowser> browser, bool show) override;
    void OnPopupSize(CefRefPtr<CefBrowser> browser, const CefRect &rect) override;
    void OnPaint(CefRefPtr<CefBrowser> browser, PaintElementType type, const RectList &dirty,
                 const void *pixels, int width, int height) override;
    void OnImeCompositionRangeChanged(CefRefPtr<CefBrowser> browser, const CefRange &range,
                                      const RectList &characters) override;
    void OnVirtualKeyboardRequested(CefRefPtr<CefBrowser> browser, TextInputMode mode) override;

    bool OnOpenURLFromTab(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                          const CefString &url, cef_window_open_disposition_t disposition,
                          bool userGesture) override;
    void OnRenderProcessTerminated(CefRefPtr<CefBrowser> browser, TerminationStatus status,
                                   int errorCode, const CefString &error) override;

private:
    bool mayDownload() const;
    // Leaves nothing of the page but its downloads.
    void endPage(CefRefPtr<CefBrowser> browser);

    Callbacks m_callbacks;
    OpenPages *m_pages;
    PageDownloads m_downloads;
    bool m_released = false;
    // The page is closed for the user, but still needed for a download.
    bool m_keptForDownload = false;
    // Kept so the page can still be laid out while it closes.
    QSize m_lastSize{1, 1};
    qreal m_lastScale = 1;

    IMPLEMENT_REFCOUNTING(PageClient);
};

} // namespace wakaba
