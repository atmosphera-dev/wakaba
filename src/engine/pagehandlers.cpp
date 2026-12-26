// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pagehandlers.h"

#include "pagedialogs.h"

#include "include/cef_browser.h"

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

} // namespace

CefRefPtr<CefJSDialogHandler> handlerFor(PageDialogs *dialogs)
{
    return new JsDialogs(dialogs);
}

} // namespace wakaba
