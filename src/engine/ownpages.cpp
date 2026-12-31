// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ownpages.h"

#include "include/cef_stream.h"
#include "include/wrapper/cef_stream_resource_handler.h"

#include <QMutexLocker>
#include <QRandomGenerator>

#include <utility>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

bool isSameDocument(const QUrl &a, const QUrl &b)
{
    return a.matches(b, QUrl::RemoveFragment);
}

// The page isn't the site's, although it is at its address: "sandbox" gives it an origin
// of its own. Scripts are allowed for Wakaba's own look at the page; the page has none
// and refuses all others.
CefResponse::HeaderMap headers()
{
    return {
            {"Content-Security-Policy", "sandbox allow-scripts"},
            {"Cache-Control", "no-store"},
    };
}

class Answer : public CefResourceRequestHandler
{
public:
    explicit Answer(QByteArray html) : m_html(std::move(html)) { }

    CefRefPtr<CefResourceHandler> GetResourceHandler(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
                                                     CefRefPtr<CefRequest>) override
    {
        // Copies the data.
        const auto stream = CefStreamReader::CreateForData(m_html.data(), size_t(m_html.size()));
        return new CefStreamResourceHandler(200, "OK", "text/html", headers(), stream);
    }

private:
    QByteArray m_html;

    IMPLEMENT_REFCOUNTING(Answer);
};

// Says that the page is somewhere else. For the history, the first address was never there.
class Redirect : public CefResourceRequestHandler
{
public:
    explicit Redirect(const QUrl &destination) : m_destination(destination) { }

    CefRefPtr<CefResourceHandler> GetResourceHandler(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
                                                     CefRefPtr<CefRequest>) override
    {
        const auto nothing = CefStreamReader::CreateForData(const_cast<char *>(""), 0);
        return new CefStreamResourceHandler(307, "Temporary Redirect", "text/html",
                                            {{"Location", m_destination.toEncoded().toStdString()},
                                             {"Cache-Control", "no-store"}},
                                            nothing);
    }

private:
    const QUrl m_destination;

    IMPLEMENT_REFCOUNTING(Redirect);
};

// Nothing is asked for, and nothing arrives.
class Refusal : public CefResourceRequestHandler
{
public:
    ReturnValue OnBeforeResourceLoad(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
                                     CefRefPtr<CefRequest>, CefRefPtr<CefCallback>) override
    {
        return RV_CANCEL;
    }

private:
    IMPLEMENT_REFCOUNTING(Refusal);
};

QString reasonFor(SiteAnswer refusal)
{
    switch (refusal) {
    case SiteAnswer::Blocked:
        return u"This site is on the list of blocked sites for %1."_s;
    case SiteAnswer::NotAllowed:
        return u"This site is not on the list of allowed sites for %1."_s;
    case SiteAnswer::Unknown:
        return u"Wakaba can't read the lists of sites for %1. No site opens there until it can."_s;
    case SiteAnswer::Opens:
        break;
    }
    Q_UNREACHABLE_RETURN({});
}

// Names that end like these belong to nobody.
constexpr auto backHost = "go-back.invalid"_L1;
constexpr auto placeHost = "open-there.invalid"_L1;

QUrl wayBack(const QString &mark)
{
    return QUrl(u"https://%1/?%2"_s.arg(backHost, mark));
}

QUrl wayTo(qsizetype place, const QString &mark)
{
    return QUrl(u"https://%1/%2?%3"_s.arg(placeHost).arg(place).arg(mark));
}

QString closedPage(const QUrl &site, SiteAnswer refusal, const OwnPageAnswers::Offer &offer)
{
    LocalPageDetails details{.address = site,
                             .reason = reasonFor(refusal),
                             .profile = offer.profile.isEmpty() ? u"this profile"_s : offer.profile,
                             .back = offer.wayBack ? wayBack(offer.mark) : QUrl()};
    for (qsizetype i = 0; i < offer.places.size(); ++i) {
        const OtherPlaces::Place &place = offer.places.at(i);
        details.places.append({.name = place.name,
                               .picture = place.picture,
                               .locked = place.locked,
                               .link = wayTo(i, offer.mark)});
    }
    return localPage(LocalPage::Blocked, details);
}

constexpr auto scheme = "wakaba"_L1;
constexpr auto closed = "closed"_L1;

} // namespace

std::optional<LocalPage> pageAbout(cef_errorcode_t problem)
{
    switch (problem) {
    case ERR_NAME_NOT_RESOLVED:
    case ERR_NAME_RESOLUTION_FAILED:
    case ERR_ICANN_NAME_COLLISION:
        return LocalPage::NoSuchPlace;
    case ERR_SSL_PINNED_KEY_NOT_IN_CERT_CHAIN:
    case ERR_SSL_SERVER_CERT_BAD_FORMAT:
        return LocalPage::NotSafe;
    case ERR_TIMED_OUT:
    case ERR_FAILED:
    case ERR_NETWORK_CHANGED:
    case ERR_EMPTY_RESPONSE:
        return LocalPage::NoAnswer;
    default:
        break;
    }
    // The ranges of net_error_list.h: first connections, then certificates.
    if (problem <= ERR_CERT_COMMON_NAME_INVALID && problem > ERR_CERT_END)
        return LocalPage::NotSafe;
    if (problem <= ERR_CONNECTION_CLOSED && problem > ERR_CERT_COMMON_NAME_INVALID)
        return LocalPage::NoAnswer;
    return std::nullopt;
}

bool isWorthAnotherScheme(cef_errorcode_t problem)
{
    switch (problem) {
    case ERR_CONNECTION_CLOSED:
    case ERR_CONNECTION_RESET:
    case ERR_CONNECTION_REFUSED:
    case ERR_CONNECTION_ABORTED:
    case ERR_CONNECTION_FAILED:
    case ERR_CONNECTION_TIMED_OUT:
    case ERR_TIMED_OUT:
    case ERR_ADDRESS_UNREACHABLE:
    // Something else than https is spoken there.
    case ERR_SSL_PROTOCOL_ERROR:
        return true;
    default:
        return false;
    }
}

SiteAnswer OwnPageAnswers::mayShow(const QUrl &address) const
{
    return isSameDocument(address, OwnPages::notAnAddress()) || OwnPages::closedSite(address)
            ? SiteAnswer::Opens
            : m_sites->page(address);
}

void OwnPageAnswers::setOffer(const Offer &offer)
{
    const QMutexLocker lock(&m_mutex);
    m_offer = offer;
}

SiteAnswer OwnPageAnswers::refusalAt(const QUrl &address) const
{
    const QMutexLocker lock(&m_mutex);
    return isSameDocument(address, m_closed) ? m_refusal : SiteAnswer::Opens;
}

void OwnPageAnswers::expect(const QString &html)
{
    const QMutexLocker lock(&m_mutex);
    m_html = html.toUtf8();
    m_redirect.clear();
    m_answered = false;
}

void OwnPageAnswers::expectRedirect(const QUrl &destination)
{
    const QMutexLocker lock(&m_mutex);
    m_html.clear();
    m_redirect = destination;
    m_answered = false;
}

bool OwnPageAnswers::wasAnswered() const
{
    const QMutexLocker lock(&m_mutex);
    return m_answered;
}

CefRefPtr<CefResourceRequestHandler> OwnPageAnswers::handlerFor(const QUrl &address)
{
    // The lists have changed since the view was asked about it.
    if (mayShow(address) != SiteAnswer::Opens)
        return new Refusal;
    const std::optional<QUrl> site = OwnPages::closedSite(address);
    const SiteAnswer refusal = site ? m_sites->page(*site) : SiteAnswer::Opens;
    if (site && refusal == SiteAnswer::Opens)
        return new Refusal;
    const QMutexLocker lock(&m_mutex);
    if (site) {
        m_closed = address;
        m_refusal = refusal;
        m_answered = true;
        return new Answer(closedPage(*site, refusal, m_offer).toUtf8());
    }
    if (!m_redirect.isEmpty())
        return new Redirect(std::exchange(m_redirect, {}));
    // Always answered here, also when the kid comes back to it.
    if (m_html.isEmpty() && isSameDocument(address, OwnPages::notAnAddress()))
        m_html = localPage(LocalPage::NotAnAddress).toUtf8();
    if (m_html.isEmpty())
        return nullptr;
    m_answered = true;
    return new Answer(std::exchange(m_html, {}));
}

OwnPages::OwnPages(Callbacks callbacks) : m_callbacks(std::move(callbacks)) { }

QUrl OwnPages::notAnAddress()
{
    return QUrl(u"https://not-an-address.invalid/"_s);
}

void OwnPages::registerScheme(CefRawPtr<CefSchemeRegistrar> registrar)
{
    // Without a host in it. No site may show or link to it.
    registrar->AddCustomScheme(scheme.data(), CEF_SCHEME_OPTION_DISPLAY_ISOLATED);
}

QUrl OwnPages::closedAddress(const QUrl &site)
{
    QUrl address;
    address.setScheme(scheme);
    address.setPath(closed);
    address.setQuery(
            QString::fromLatin1(QUrl::toPercentEncoding(QString::fromLatin1(site.toEncoded()))),
            QUrl::StrictMode);
    return address;
}

std::optional<QUrl> OwnPages::closedSite(const QUrl &address)
{
    if (address.scheme() != scheme || address.path() != closed)
        return std::nullopt;
    const QUrl site = QUrl::fromEncoded(
            QByteArray::fromPercentEncoding(address.query(QUrl::FullyEncoded).toLatin1()));
    return linkTarget(site).isEmpty() ? std::nullopt : std::optional(site);
}

bool OwnPages::isOwnAddress(const QUrl &address)
{
    return address.scheme() == scheme;
}

QString OwnPages::addressToShow(const QUrl &address)
{
    if (const std::optional<QUrl> site = closedSite(address))
        return site->toString(QUrl::FullyEncoded);
    return isOwnAddress(address) || address == notAnAddress() ? QString() : address.toString();
}

QString OwnPages::titleToShow(const QString &title)
{
    // Not a page that is called "Wakaba: a word".
    if (!title.startsWith(scheme + u':') || title.contains(u' '))
        return title;
    const std::optional<QUrl> site = closedSite(QUrl(title));
    return site ? site->host() : QString();
}

void OwnPages::setSites(std::shared_ptr<const SiteGate> sites)
{
    m_answers = new OwnPageAnswers(std::move(sites));
}

bool OwnPages::isForSites(const QUrl &address)
{
    return !isSameDocument(address, notAnAddress()) && !closedSite(address)
            && address.host() != backHost && address.host() != placeHost;
}

void OwnPages::setAttempts(const QUrl &first, const QUrl &otherwise)
{
    m_first = first;
    m_otherwise = otherwise;
}

// Whether this address is the first, and there is another one to try.
bool OwnPages::isOtherAttempt(const QUrl &address) const
{
    return !m_otherwise.isEmpty() && isSameDocument(address, m_first);
}

bool OwnPages::showStopped(const QUrl &address)
{
    if (m_shown || m_coming || linkTarget(address).isEmpty())
        return false;
    show(LocalPage::Stopped, address);
    return true;
}

void OwnPages::cancel()
{
    giveUp();
    m_newest = QUrl();
}

void OwnPages::giveUp()
{
    m_coming = false;
    m_redirecting = false;
}

void OwnPages::reset()
{
    giveUp();
    m_newest.reset();
    setAttempts({}, {});
    m_underWay = false;
    m_offer = {};
    m_answers->setOffer({});
    m_closedSite.clear();
    setShown(false, false);
}

bool OwnPages::useLink(const QUrl &address)
{
    if (!m_shown || m_coming || m_refusal == SiteAnswer::Opens)
        return false;
    if (address == wayBack(m_offer.mark)) {
        m_callbacks.wentBack();
        return true;
    }
    for (qsizetype i = 0; i < m_offer.places.size(); ++i) {
        if (address == wayTo(i, m_offer.mark)) {
            m_callbacks.placeChosen(m_offer.places.at(i), m_closedSite);
            return true;
        }
    }
    return false;
}

bool OwnPages::allows(const QUrl &address, Source source)
{
    if (source == Source::Page && useLink(address))
        return false;
    if (source != Source::Wakaba && !isForSites(address))
        return false;
    const std::optional<QUrl> site = closedSite(address);
    // The kid came back to it, and by now the site opens.
    if (site && m_answers->mayShow(*site) == SiteAnswer::Opens) {
        m_callbacks.followed(*site);
        return false;
    }
    const bool isRefused = m_answers->mayShow(address) != SiteAnswer::Opens;
    if (site) {
        OtherPlaces others;
        m_callbacks.placesAsked(others);
        m_offer = {.wayBack = m_wayBack,
                   .mark = QString::number(QRandomGenerator::system()->generate64(), 36)
                           + QString::number(QRandomGenerator::system()->generate64(), 36),
                   .profile = others.profile,
                   .places = others.list};
        m_closedSite = *site;
        m_answers->setOffer(m_offer);
    }
    if (source == Source::Redirect) {
        if (isRefused) {
            m_callbacks.refused(address);
            return false;
        }
        // Until Alloy has begun with the newest, this is still about an earlier one.
        if (!m_newest || !m_newest->isEmpty())
            m_newest = address;
        return true;
    }
    if (source == Source::Page) {
        if (m_coming)
            return false;
        // The only way out of these pages is the address they name. Wakaba goes there by
        // itself: to the site this is a visit and not a link from somewhere.
        if (m_shown) {
            if (isSameDocument(address, m_address))
                m_callbacks.followed(m_address);
            return false;
        }
    }
    // The site isn't even asked for: what it has stored could answer.
    if (isRefused) {
        giveUp();
        m_callbacks.refused(address);
        return false;
    }
    // These pages have no link to an address.
    if (site || isSameDocument(address, notAnAddress()))
        m_address.clear();
    m_newest = address;
    m_earlierIsOwn = m_answers->wasAnswered();
    m_underWay = true;
    // Neither could be reached: trying again starts with the first.
    const bool startsAgain =
            m_shown && !m_coming && !m_otherwise.isEmpty() && isSameDocument(address, m_otherwise);
    if (m_redirecting)
        m_answers->expectRedirect(m_otherwise);
    else if (startsAgain)
        m_answers->expectRedirect(m_first);
    else
        m_answers->expect(m_coming ? m_html : QString());
    return true;
}

bool OwnPages::arrived(const QUrl &address)
{
    if (m_newest && (m_newest->isEmpty() || !isSameDocument(*m_newest, address))) {
        const bool hasBegun = !m_newest->isEmpty();
        setShown(hasBegun ? m_earlierIsOwn : m_answers->wasAnswered(), false);
        return false;
    }
    m_newest.reset();
    m_underWay = false;
    giveUp();
    // Whoever has a hold on the window can empty it, and nobody is asked about that. Then
    // nothing in it is Wakaba's any more.
    if (address.scheme() == "about"_L1) {
        setShown(false, false);
        return true;
    }
    m_refusal = m_answers->refusalAt(address);
    if (!m_answers->wasAnswered())
        setAttempts({}, {});
    setShown(m_answers->wasAnswered(), false);
    return true;
}

void OwnPages::ended()
{
    m_newest.reset();
}

bool OwnPages::failed(cef_errorcode_t problem, const QUrl &address)
{
    // Something newer took its place, or part of the page is there already.
    if (problem == ERR_ABORTED || !m_underWay)
        return true;
    m_underWay = false;
    // Never in a circle.
    if ((m_coming && !m_redirecting) || m_answers->wasAnswered()) {
        reset();
        return false;
    }
    if (!m_redirecting && isOtherAttempt(address) && isWorthAnotherScheme(problem)) {
        m_coming = true;
        m_redirecting = true;
        m_callbacks.load(address);
        return true;
    }
    giveUp();
    const auto page = pageAbout(problem);
    if (page && !linkTarget(address).isEmpty())
        show(*page, address);
    else
        setShown(false, true);
    return true;
}

void OwnPages::setShown(bool ownPage, bool engineMessage)
{
    const bool hadOwnPage = std::exchange(m_shown, ownPage);
    const bool hadEngineMessage = std::exchange(m_engineMessage, engineMessage);
    if (hadOwnPage != ownPage || hadEngineMessage != engineMessage)
        m_callbacks.changed();
}

void OwnPages::show(LocalPage page, const QUrl &address)
{
    m_address = address;
    // Without the place in the page, which would make the link a jump inside this one.
    m_html = localPage(page, {.address = address.adjusted(QUrl::RemoveFragment)});
    m_coming = true;
    m_callbacks.load(address);
}

} // namespace wakaba
