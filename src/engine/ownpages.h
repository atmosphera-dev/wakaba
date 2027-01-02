// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "localpage.h"
#include "otherplaces.h"
#include "sitegate.h"
#include "startpage.h"

#include "include/cef_request_handler.h"
#include "include/cef_scheme.h"

#include <QByteArray>
#include <QMutex>
#include <QString>
#include <QUrl>

#include <functional>
#include <memory>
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
    // Without lists of sites everything opens.
    explicit OwnPageAnswers(std::shared_ptr<const SiteGate> sites = std::make_shared<SiteGate>(),
                            std::shared_ptr<const StartPage> startPage = nullptr)
        : m_sites(std::move(sites)), m_startPage(std::move(startPage))
    {
    }

    // Whether this page may be shown. Wakaba's own always may.
    SiteAnswer mayShow(const QUrl &address) const;
    // What the page about a site that may not be shown has besides the reason.
    struct Offer
    {
        // Whether there is something to go back to.
        bool wayBack = false;
        // Makes the links work.
        QString mark;
        // The handle, and where else the site can be opened.
        QString profile;
        QList<OtherPlaces::Place> places;
    };
    void setOffer(const Offer &offer);
    // What everything else in the page is asked about; see partHandler().
    const std::shared_ptr<const SiteGate> &sites() const { return m_sites; }
    // Why the page at this address is that page. Opens when it isn't. Requests can come out of
    // order, so the last answer may have been about another one.
    SiteAnswer refusalAt(const QUrl &address) const;

    // A page is about to be requested. With html, the answer is that and not the site's.
    void expect(const QString &html = {});
    // A page is about to be requested, and the answer is to look at another address.
    void expectRedirect(const QUrl &destination);

    // Null when the site itself should answer. Called on Alloy's IO thread. A site that may not
    // be shown never does, whatever was expected: requests can come out of order.
    CefRefPtr<CefResourceRequestHandler> handlerFor(const QUrl &address);
    // The same for the page that a new tab begins with, and the files beside it.
    CefRefPtr<CefResourceRequestHandler> startPageHandler(const QUrl &address,
                                                          StartPage::Asker asker);
    // The view has this page now.
    void pageArrived(const QUrl &address);

private:
    const std::shared_ptr<const SiteGate> m_sites;
    const std::shared_ptr<const StartPage> m_startPage;
    mutable QMutex m_mutex;
    Offer m_offer;
    // The last one of these pages that was answered, and why.
    QUrl m_closed;
    SiteAnswer m_refusal = SiteAnswer::Opens;
    QByteArray m_html;
    QUrl m_redirect;
    // Whether the view has the page that a new tab begins with, or just asked for it.
    bool m_atStart = false;

    IMPLEMENT_REFCOUNTING(OwnPageAnswers);
};

// Shows Wakaba's own pages in one page view, where the page of a site can't be shown.
//
// Such a page has an address of its own, that no site can have; see addressOf(). At the address
// of the site, something that the site left behind could answer, and Alloy would keep a record
// of a site that isn't there. In the history it comes after the site, so whoever goes back has to
// go past both. Coming back to it asks the site again.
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
        // This site may not be shown. Wakaba's page about that is at closedAddress(), and can't
        // be opened at once either.
        std::function<void(const QUrl &)> refused;
        // The kid wants to go back from that page; the same.
        std::function<void()> wentBack;
        // What that page is to offer. Asked each time, because it changes.
        std::function<void(OtherPlaces &)> placesAsked;
        // The kid chose one of them for this site; the same as with followed.
        std::function<void(const OtherPlaces::Place &, const QUrl &)> placeChosen;
        // Whether what this site has stored can't be read. Has to be answered once, now or later,
        // and not after this object has gone.
        std::function<void(const QUrl &, std::function<void(bool isDamaged)>)> damageAsked;
        // The engine shows its own message about this address.
        std::function<void(const QUrl &)> engineSaid;
        // isShown() or isEngineMessage() has changed.
        std::function<void()> changed;
    };

    explicit OwnPages(Callbacks callbacks);

    // Where such a page is, and which site it is about if there is one. No site can have such an
    // address, and Alloy keeps no record of it.
    static QUrl addressOf(LocalPage page, const QUrl &site = {});
    static std::optional<QUrl> siteOf(const QUrl &address);
    // What was typed isn't one, so there is nothing that this page is about.
    static QUrl notAnAddress();
    // To be called in every process when Alloy asks for them.
    static void registerScheme(CefRawPtr<CefSchemeRegistrar> registrar);
    // The same for the page about a site that may not be shown.
    static QUrl closedAddress(const QUrl &site);
    static std::optional<QUrl> closedSite(const QUrl &address);

    // The lists of sites that count and the start page, before the view goes anywhere.
    void setSites(std::shared_ptr<const SiteGate> sites,
                  std::shared_ptr<const StartPage> startPage = nullptr);
    // Whether it is at an address that only Wakaba can answer; see registerScheme().
    static bool isOwnAddress(const QUrl &address);
    // What people see of an address, or of the title that the engine makes of one: nothing of
    // Wakaba's own, but the site that it is about.
    static QString addressToShow(const QUrl &address);
    static QString titleToShow(const QString &title);
    // How many steps back the last page is, or 0. The addresses are those of the history up to the
    // page that is there, which only counts itself with fromHere. A page about a problem isn't one
    // to go back to, nor is the try right before it that led to it.
    static int stepsBack(const QList<QUrl> &history, bool fromHere,
                         const std::function<bool(const QUrl &site)> &counts);
    // Whether that is the address of a site, and not one that only means something to Wakaba.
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
    // Where the newest navigation leads by now, if Alloy has begun with it.
    QUrl underWay() const { return m_newest.value_or(QUrl()); }
    // Whether that page can offer to go back; before it is asked for.
    void setWayBack(bool exists) { m_wayBack = exists; }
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

    // Why the view shows Wakaba's page instead of the site. Opens when it doesn't.
    SiteAnswer refusal() const { return m_shown ? m_refusal : SiteAnswer::Opens; }

    CefRefPtr<OwnPageAnswers> answers() const { return m_answers; }

private:
    void giveUp();
    // Whether this is a link of the page about a site that may not be shown.
    bool useLink(const QUrl &address);
    void show(LocalPage page, const QUrl &address);
    bool isOtherAttempt(const QUrl &address) const;
    void setShown(bool ownPage, bool engineMessage);

    const Callbacks m_callbacks;
    CefRefPtr<OwnPageAnswers> m_answers = new OwnPageAnswers;
    SiteAnswer m_refusal = SiteAnswer::Opens;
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
    // Goes up whenever something is given up, so that an answer about that comes too late.
    quint64 m_question = 0;
    // Between the start of a navigation and the arrival of its page.
    bool m_underWay = false;
    // Where the newest navigation leads by now, in Alloy's own words. Empty until Alloy has
    // begun with it, and nothing when none is on its way.
    std::optional<QUrl> m_newest;
    bool m_wayBack = false;
    // The page about a site that may not be shown, and that site. Whoever has a hold on its
    // window, like the page that opened it, can send it to an address, but doesn't know the mark.
    OwnPageAnswers::Offer m_offer;
    QUrl m_closedSite;
};

} // namespace wakaba
