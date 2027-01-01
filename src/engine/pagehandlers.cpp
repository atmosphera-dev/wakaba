// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pagehandlers.h"

#include "filerequest.h"
#include "ownpages.h"
#include "pagedialogs.h"
#include "pagesearch.h"
#include "pagetarget.h"

#include "include/cef_browser.h"
#include "include/cef_image.h"

#include <QPointer>

#include <algorithm>
#include <utility>

namespace wakaba {

namespace {

QString toQString(const CefString &text)
{
    return QString::fromStdU16String(text.ToString16());
}

QList<PageFrame> framesOf(const CefRefPtr<CefBrowser> &browser)
{
    std::vector<CefString> names;
    browser->GetFrameIdentifiers(names);
    QList<PageFrame> result;
    for (const CefString &name : names) {
        PageFrame frame;
        if (const auto native = browser->GetFrameByIdentifier(name)) {
            frame.address = QUrl(toQString(native->GetURL()));
            if (const auto parent = native->GetParent())
                frame.parent = std::ranges::find(names, parent->GetIdentifier()) - names.begin();
        }
        result << frame;
    }
    // A frame that isn't listed can't be followed.
    for (PageFrame &frame : result) {
        if (frame.parent >= result.size())
            frame.parent = -1;
    }
    return result;
}

PageDialogs::Answer answerTo(CefRefPtr<CefJSDialogCallback> callback)
{
    return [callback](bool accepted, const QString &text) {
        callback->Continue(accepted, text.toStdU16String());
    };
}

class JsDialogs : public CefJSDialogHandler
{
public:
    explicit JsDialogs(PageDialogs *dialogs) : m_dialogs(dialogs) { }

    bool OnJSDialog(CefRefPtr<CefBrowser> browser, const CefString &frame, JSDialogType type,
                    const CefString &message, const CefString &suggestion,
                    CefRefPtr<CefJSDialogCallback> callback, bool &suppress) override
    {
        const auto kind = type == JSDIALOGTYPE_ALERT ? PageDialogs::Kind::Alert
                : type == JSDIALOGTYPE_CONFIRM       ? PageDialogs::Kind::Confirm
                                                     : PageDialogs::Kind::Prompt;
        suppress = !m_dialogs
                || !m_dialogs->ask(kind, askingSite(QUrl(toQString(frame)), framesOf(browser)),
                                   toQString(message), toQString(suggestion), answerTo(callback));
        return !suppress;
    }

    // Alloy's text is the same for every page.
    bool OnBeforeUnloadDialog(CefRefPtr<CefBrowser>, const CefString &, bool isReload,
                              CefRefPtr<CefJSDialogCallback> callback) override
    {
        if (m_dialogs)
            m_dialogs->askToLeave(isReload, answerTo(callback));
        else
            callback->Continue(true, CefString());
        return true;
    }

    void OnResetDialogState(CefRefPtr<CefBrowser>) override
    {
        if (m_dialogs)
            m_dialogs->withdraw();
    }

private:
    const QPointer<PageDialogs> m_dialogs;

    IMPLEMENT_REFCOUNTING(JsDialogs);
};

class PictureReader : public CefDownloadImageCallback
{
public:
    explicit PictureReader(std::function<void(const QByteArray &)> done) : m_done(std::move(done))
    {
    }

    void OnDownloadImageFinished(const CefString &, int, CefRefPtr<CefImage> image) override
    {
        int width = 0;
        int height = 0;
        const CefRefPtr<CefBinaryValue> png =
                image ? image->GetAsPNG(1, true, width, height) : nullptr;
        m_done(png ? QByteArray(static_cast<const char *>(png->GetRawData()),
                                qsizetype(png->GetSize()))
                   : QByteArray());
    }

private:
    const std::function<void(const QByteArray &)> m_done;

    IMPLEMENT_REFCOUNTING(PictureReader);
};

class ContextMenus : public CefContextMenuHandler
{
public:
    explicit ContextMenus(PageTarget *target) : m_target(target) { }

    // Also removes the engine's own "View page source", which writes the page to /tmp.
    void OnBeforeContextMenu(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
                             CefRefPtr<CefContextMenuParams>,
                             CefRefPtr<CefMenuModel> model) override
    {
        model->Clear();
        // An empty menu isn't asked for. Nothing shows this one.
        model->AddItem(MENU_ID_USER_FIRST, "Wakaba");
    }

    bool RunContextMenu(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                        CefRefPtr<CefContextMenuParams> params, CefRefPtr<CefMenuModel>,
                        CefRefPtr<CefRunContextMenuCallback> callback) override
    {
        if (!m_target) {
            callback->Cancel();
            return true;
        }
        const auto edits = params->GetEditStateFlags();
        PageTarget::Place place;
        place.position = QPointF(params->GetXCoord(), params->GetYCoord());
        // A link that only means something to Wakaba leads nowhere anywhere else.
        const QUrl link = webLink(toQString(params->GetLinkUrl()));
        place.canFollow = OwnPages::isForSites(link);
        place.link = place.canFollow ? link : QUrl();
        place.hasPicture =
                params->GetMediaType() == CM_MEDIATYPE_IMAGE && params->HasImageContents();
        place.canCopy = (edits & CM_EDITFLAG_CAN_COPY) && !params->GetSelectionText().empty();
        place.takesText = params->IsEditable();
        place.canPaste = place.takesText && (edits & CM_EDITFLAG_CAN_PASTE);

        PageTarget::Actions actions;
        actions.copy = [frame] { frame->Copy(); };
        actions.paste = [frame] { frame->Paste(); };
        actions.readPicture = [browser, source = params->GetSourceUrl()](auto done) {
            browser->GetHost()->DownloadImage(source, false, 0, false,
                                              new PictureReader(std::move(done)));
        };
        actions.ended = [callback] { callback->Cancel(); };
        m_target->ask(std::move(place), std::move(actions));
        return true;
    }

    void OnContextMenuDismissed(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>) override
    {
        if (m_target)
            m_target->close();
    }

private:
    const QPointer<PageTarget> m_target;

    IMPLEMENT_REFCOUNTING(ContextMenus);
};

class FileDialogs : public CefDialogHandler
{
public:
    explicit FileDialogs(FileRequest *files) : m_files(files) { }

    bool OnFileDialog(CefRefPtr<CefBrowser>, FileDialogMode mode, const CefString &,
                      const CefString &, const std::vector<CefString> &,
                      const std::vector<CefString> &extensions, const std::vector<CefString> &,
                      CefRefPtr<CefFileDialogCallback> callback) override
    {
        // Saving is what downloads do. After choosing a folder Alloy ends the program: it
        // can't show Chromium's question whether to upload it.
        if (!m_files || mode == FILE_DIALOG_SAVE || mode == FILE_DIALOG_OPEN_FOLDER) {
            callback->Cancel();
            return true;
        }
        const auto kind = mode == FILE_DIALOG_OPEN_MULTIPLE ? FileRequest::Kind::Files
                                                            : FileRequest::Kind::File;
        QStringList lists;
        for (const CefString &list : extensions)
            lists << toQString(list);
        // A kind of file without a known extension means that any name can fit.
        const bool anyName = lists.contains(QString());
        m_files->ask(kind, anyName ? QStringList() : namePatterns(lists),
                     [callback](const QStringList &paths) {
                         std::vector<CefString> chosen;
                         for (const QString &path : paths)
                             chosen.emplace_back(path.toStdU16String());
                         if (chosen.empty())
                             callback->Cancel();
                         else
                             callback->Continue(chosen);
                     });
        return true;
    }

private:
    const QPointer<FileRequest> m_files;

    IMPLEMENT_REFCOUNTING(FileDialogs);
};

class FindResults : public CefFindHandler
{
public:
    explicit FindResults(PageSearch *search) : m_search(search) { }

    void OnFindResult(CefRefPtr<CefBrowser>, int, int count, const CefRect &, int current,
                      bool isLast) override
    {
        if (m_search)
            m_search->found(count, current, isLast);
    }

private:
    const QPointer<PageSearch> m_search;

    IMPLEMENT_REFCOUNTING(FindResults);
};

} // namespace

CefRefPtr<CefJSDialogHandler> handlerFor(PageDialogs *dialogs)
{
    return new JsDialogs(dialogs);
}

CefRefPtr<CefContextMenuHandler> handlerFor(PageTarget *target)
{
    return new ContextMenus(target);
}

CefRefPtr<CefDialogHandler> handlerFor(FileRequest *files)
{
    return new FileDialogs(files);
}

CefRefPtr<CefFindHandler> handlerFor(PageSearch *search)
{
    return new FindResults(search);
}

} // namespace wakaba
