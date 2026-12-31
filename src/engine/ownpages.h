// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "localpage.h"

#include "include/cef_request_handler.h"

#include <QByteArray>
#include <QMutex>
#include <QString>
#include <QUrl>

#include <functional>
#include <optional>

namespace wakaba {

// The page that explains this problem. Nothing for the others, which keep the engine's
// own message.
std::optional<LocalPage> pageAbout(cef_errorcode_t problem);

// Whether no connection was possible there, although this computer is online. The same
// place may still answer to http instead of https, or the other way round.
bool isWorthAnotherScheme(cef_errorcode_t problem);

// Answers Alloy's requests for Wakaba's own pages, so that they never reach the network.
class OwnPageAnswers : public CefBaseRefCounted
{
public:
    // A page is about to be requested. With html, the answer is that and not the site's.
    void expect(const QString &html = {});
    // A page is about to be requested, and the answer is to look at another address.
    void expectRedirect(const QUrl &destination);
    // Whether that request was answered here with a page.
    bool wasAnswered() const;

    // Null when the site itself should answer. Called on Alloy's IO thread.
    CefRefPtr<CefResourceRequestHandler> handlerFor(const QUrl &address);

private:
    mutable QMutex m_mutex;
    QByteArray m_html;
    QUrl m_redirect;
    bool m_answered = false;

    IMPLEMENT_REFCOUNTING(OwnPageAnswers);
};

// Shows Wakaba's own pages in one page view, where the page of a site can't be shown.
//
// Such a page is loaded from the address it is about, so Back, Forward and Reload work as
// for every page. It can't act for the site: it has an origin of its own.
class OwnPages
{
public:
    // Who wants to go somewhere: the kid with Wakaba's own controls, the page with a link
    // or a script, or the site that answers from somewhere else.
    enum class Source { Wakaba, Page, Redirect };

    struct Callbacks
    {
        // Opens an address in the view.
        std::function<void(const QUrl &)> load;
        // The kid followed the link of the shown page. Alloy is still asking about it, so
        // the address can only be opened later.
        std::function<void(const QUrl &)> followed;
        // isShown() or isEngineMessage() has changed.
        std::function<void()> changed;
    };

    explicit OwnPages(Callbacks callbacks);

    // The address of the page "not an address". It exists nowhere else.
    static QUrl notAnAddress();
    // Whether the page of a site may lead there.
    static bool isForSites(const QUrl &address);

    // Whether the page in the view is one of Wakaba's.
    bool isShown() const { return m_shown; }
    // Whether it is the engine's own message, for a problem no page here is about.
    bool isEngineMessage() const { return m_engineMessage; }
    // Whether one is on its way. What the view has meanwhile is not worth seeing.
    bool isComing() const { return m_coming; }

    // The view is about to go to the first address. If no connection is possible there, it
    // goes to the other one, as if it had been asked for in the first place.
    void setAttempts(const QUrl &first, const QUrl &otherwise);

    // The page at this address ended by itself. False when there is nothing to show
    // instead, for example because that was Wakaba's own page.
    bool showStopped(const QUrl &address);
    // The kid goes somewhere else.
    void cancel();
    // The page was closed.
    void reset();

    // What Alloy tells about the page itself, not its frames.

    // Whether the view may go there.
    bool allows(const QUrl &address, Source source);
    // Returns whether it is the page that was asked for last. An earlier one can still arrive
    // after that, when Alloy had it already; then the newer one is still on its way.
    bool arrived(const QUrl &address);
    // Nothing is on its way any more: it was stopped, or it was no page but a file.
    void ended();
    // False when there is no own page left to try.
    bool failed(cef_errorcode_t problem, const QUrl &address);

    CefRefPtr<OwnPageAnswers> answers() const { return m_answers; }

private:
    void giveUp();
    void show(LocalPage page, const QUrl &address);
    bool isOtherAttempt(const QUrl &address) const;
    void setShown(bool ownPage, bool engineMessage);

    const Callbacks m_callbacks;
    const CefRefPtr<OwnPageAnswers> m_answers = new OwnPageAnswers;
    // What the shown page, or the one that is coming, is about.
    QUrl m_address;
    QString m_html;
    // Where else to look when the first can't be reached. Kept while there is no page, so
    // that trying again tries both again.
    QUrl m_first;
    QUrl m_otherwise;
    // Whether the other one is on its way.
    bool m_redirecting = false;
    bool m_shown = false;
    bool m_engineMessage = false;
    bool m_coming = false;
    // Between the start of a navigation and the arrival of its page.
    bool m_underWay = false;
    // Where the newest navigation leads by now, in Alloy's own words. Empty until Alloy has
    // begun with it, and nothing when none is on its way.
    std::optional<QUrl> m_newest;
    // Whether the page asked for before that one is Wakaba's.
    bool m_earlierIsOwn = false;
};

} // namespace wakaba
