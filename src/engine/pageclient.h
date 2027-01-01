// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ownpages.h"
#include "pagedownloads.h"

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
                   public CefDisplayHandler,
                   public CefDownloadHandler,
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
        std::function<void(const CefRange &range)> selectionChanged;
        std::function<void(const CefRange &range)> compositionChanged;
        std::function<void(const QString &title)> titleChanged;
        std::function<void(bool full)> fullScreenChanged;
        std::function<void(const QString &address)> addressChanged;
        std::function<void(const Loading &state)> loadingChanged;
        // These three are about the page itself, not its frames; see OwnPages.
        std::function<bool(const QUrl &address, OwnPages::Source source)> mayGo;
        // A new page took the place of the last one.
        std::function<void(const QString &address)> arrived;
        std::function<void(cef_errorcode_t problem, const QUrl &address)> failed;
        // The page wants to open another page; see PopupRequest.
        std::function<void(PopupRequest &)> popupAsked;
        // The page is about to go to this address because the user clicked something in it.
        std::function<void(const QUrl &address)> linkFollowed;
        std::function<void()> processGone;
        // Whether the user is on this page. Only then it may offer a download.
        std::function<bool()> inUse;
        // Whether a file may come from this address. If not, the view says why.
        std::function<bool(const QUrl &address)> mayFetch;
        // A requested close (including a script), or unrequested native retirement.
        std::function<void(bool requested)> closed;
    };

    // Parts that answer for themselves; see pagehandlers.h.
    struct Handlers
    {
        CefRefPtr<CefJSDialogHandler> dialogs;
        CefRefPtr<CefContextMenuHandler> menus;
        CefRefPtr<CefDialogHandler> files;
        CefRefPtr<CefFindHandler> search;
    };

    PageClient(Callbacks callbacks, Handlers handlers, OpenPages *pages,
               CefRefPtr<OwnPageAnswers> answers);

    // No callback is called after this. The page itself may live on until Alloy
    // has closed it.
    void release();

    // Closes the page after release(). While a download from it goes on, it stays open
    // where nobody sees or hears it.
    void close(CefRefPtr<CefBrowser> browser);

    // Where to ask about downloads; without it they are refused.
    void setDownloads(DownloadList *list);
    // The user went somewhere else.
    void startOver();

    CefRefPtr<CefContextMenuHandler> GetContextMenuHandler() override { return m_handlers.menus; }
    CefRefPtr<CefDialogHandler> GetDialogHandler() override { return m_handlers.files; }
    CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
    CefRefPtr<CefDownloadHandler> GetDownloadHandler() override { return this; }
    CefRefPtr<CefFindHandler> GetFindHandler() override { return m_handlers.search; }
    CefRefPtr<CefJSDialogHandler> GetJSDialogHandler() override { return m_handlers.dialogs; }
    CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
    CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }
    CefRefPtr<CefPermissionHandler> GetPermissionHandler() override { return this; }
    CefRefPtr<CefRenderHandler> GetRenderHandler() override { return this; }
    CefRefPtr<CefRequestHandler> GetRequestHandler() override { return this; }

    void OnAddressChange(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                         const CefString &url) override;
    void OnTitleChange(CefRefPtr<CefBrowser> browser, const CefString &title) override;
    void OnFullscreenModeChange(CefRefPtr<CefBrowser> browser, bool full) override;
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

    bool OnBeforePopup(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, int popupId,
                       const CefString &url, const CefString &frameName,
                       cef_window_open_disposition_t disposition, bool userGesture,
                       const CefPopupFeatures &features, CefWindowInfo &windowInfo,
                       CefRefPtr<CefClient> &client, CefBrowserSettings &settings,
                       CefRefPtr<CefDictionaryValue> &extraInfo, bool *noOpener) override;
    void OnBeforePopupAborted(CefRefPtr<CefBrowser> browser, int popupId) override;
    void OnAfterCreated(CefRefPtr<CefBrowser> browser) override;
    bool DoClose(CefRefPtr<CefBrowser> browser) override;
    void OnBeforeClose(CefRefPtr<CefBrowser> browser) override;

    void OnLoadingStateChange(CefRefPtr<CefBrowser> browser, bool loading, bool canGoBack,
                              bool canGoForward) override;
    void OnLoadStart(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                     TransitionType transition) override;
    void OnLoadError(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, ErrorCode problem,
                     const CefString &text, const CefString &url) override;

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
    void OnTextSelectionChanged(CefRefPtr<CefBrowser> browser, const CefString &text,
                                const CefRange &range) override;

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
    bool mayDownload() const;
    // Leaves nothing of the page but its downloads.
    void endPage(CefRefPtr<CefBrowser> browser);

    Callbacks m_callbacks;
    Handlers m_handlers;
    OpenPages *m_pages;
    const CefRefPtr<OwnPageAnswers> m_answers;
    PageDownloads m_downloads;
    bool m_released = false;
    bool m_created = false;
    bool m_closeRequested = false;
    // The popups of this page that Alloy is still creating.
    std::map<int, CefRefPtr<PageClient>> m_popups;
    // The page is closed for the user, but still needed for a download.
    bool m_keptForDownload = false;
    // Kept so the page can still be laid out while it closes.
    QSize m_lastSize{1, 1};
    qreal m_lastScale = 1;

    IMPLEMENT_REFCOUNTING(PageClient);
};

} // namespace wakaba
