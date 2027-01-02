// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ownpages.h"

#include "engineaddress.h"
#include "pageanswers.h"

#include "include/cef_stream.h"
#include "include/wrapper/cef_stream_resource_handler.h"

#include <QMutexLocker>
#include <QRandomGenerator>

#include <utility>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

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

// What Wakaba's page is called in its address.
QString nameOf(LocalPage page)
{
    switch (page) {
    case LocalPage::NotAnAddress:
        return u"not-an-address"_s;
    case LocalPage::NoSuchPlace:
        return u"no-such-place"_s;
    case LocalPage::NoAnswer:
        return u"no-answer"_s;
    case LocalPage::Damaged:
        return u"damaged"_s;
    case LocalPage::NotSafe:
        return u"not-safe"_s;
    case LocalPage::Blocked:
        return closed;
    case LocalPage::Stopped:
        return u"stopped"_s;
    }
    Q_UNREACHABLE_RETURN({});
}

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
    // The engine doesn't connect to ports that belong to something else than web pages.
    case ERR_UNSAFE_PORT:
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
    return OwnPages::isOwnAddress(address) ? SiteAnswer::Opens : m_sites->page(address);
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
}

void OwnPageAnswers::expectRedirect(const QUrl &destination)
{
    const QMutexLocker lock(&m_mutex);
    m_html.clear();
    m_redirect = destination;
}

CefRefPtr<CefResourceRequestHandler> OwnPageAnswers::handlerFor(const QUrl &address)
{
    // The lists have changed since the view was asked about it.
    if (mayShow(address) != SiteAnswer::Opens)
        return refusal();
    const std::optional<QUrl> site = OwnPages::closedSite(address);
    const SiteAnswer answer = site ? m_sites->page(*site) : SiteAnswer::Opens;
    if (site && answer == SiteAnswer::Opens)
        return refusal();
    const QMutexLocker lock(&m_mutex);
    if (site) {
        m_closed = address;
        m_refusal = answer;
        return answerWith(closedPage(*site, answer, m_offer).toUtf8(), "text/html", headers());
    }
    if (!m_redirect.isEmpty())
        return new Redirect(std::exchange(m_redirect, {}));
    // Always answered here, also when the kid comes back to it.
    if (m_html.isEmpty() && isSameDocument(address, OwnPages::notAnAddress()))
        m_html = localPage(LocalPage::NotAnAddress).toUtf8();
    if (m_html.isEmpty())
        return OwnPages::isOwnAddress(address) ? refusal() : nullptr;
    return answerWith(std::exchange(m_html, {}), "text/html", headers());
}

CefRefPtr<CefResourceRequestHandler> OwnPageAnswers::startPageHandler(const QUrl &address,
                                                                      StartPage::Asker asker)
{
    const QMutexLocker lock(&m_mutex);
    // Only what is there, or about to be, can be the page itself.
    if (asker == StartPage::Asker::Page && !m_atStart)
        asker = StartPage::Asker::Other;
    const auto file = m_startPage ? m_startPage->fileAt(address, asker) : std::nullopt;
    if (!file)
        return refusal();
    if (asker == StartPage::Asker::View)
        m_atStart = true;
    // "sandbox" gives it an origin of its own, and so Alloy keeps no record of it. Scripts are for
    // Wakaba's own look at the page; the page can have none. Its links work as anywhere.
    static const CefResponse::HeaderMap headers{
            {"Content-Security-Policy",
             "sandbox allow-scripts allow-forms allow-downloads allow-popups "
             "allow-popups-to-escape-sandbox; default-src 'none'; style-src 'unsafe-inline'; "
             "img-src page: data:; font-src page:; base-uri 'none'"},
            {"Access-Control-Allow-Origin", "null"},
            {"Referrer-Policy", "no-referrer"},
            {"Cache-Control", "no-store"},
    };
    return answerWith(file->data, file->type, headers);
}

void OwnPageAnswers::pageArrived(const QUrl &address)
{
    const QMutexLocker lock(&m_mutex);
    m_atStart = address == StartPage::address();
}

OwnPages::OwnPages(Callbacks callbacks) : m_callbacks(std::move(callbacks)) { }

QUrl OwnPages::notAnAddress()
{
    return addressOf(LocalPage::NotAnAddress);
}

void OwnPages::registerScheme(CefRawPtr<CefSchemeRegistrar> registrar)
{
    // Without a host in it. No site may show or link to it.
    registrar->AddCustomScheme(scheme.data(), CEF_SCHEME_OPTION_DISPLAY_ISOLATED);
}

QUrl OwnPages::addressOf(LocalPage page, const QUrl &site)
{
    QUrl address;
    address.setScheme(scheme);
    address.setPath(nameOf(page));
    if (!site.isEmpty()) {
        address.setQuery(
                QString::fromLatin1(QUrl::toPercentEncoding(QString::fromLatin1(site.toEncoded()))),
                QUrl::StrictMode);
    }
    return address;
}

std::optional<QUrl> OwnPages::siteOf(const QUrl &address)
{
    if (!isOwnAddress(address))
        return std::nullopt;
    const QUrl site = QUrl::fromEncoded(
            QByteArray::fromPercentEncoding(address.query(QUrl::FullyEncoded).toLatin1()));
    return linkTarget(site).isEmpty() ? std::nullopt : std::optional(site);
}

QUrl OwnPages::closedAddress(const QUrl &site)
{
    return addressOf(LocalPage::Blocked, site);
}

std::optional<QUrl> OwnPages::closedSite(const QUrl &address)
{
    return address.path() == closed ? siteOf(address) : std::nullopt;
}

bool OwnPages::isOwnAddress(const QUrl &address)
{
    return address.scheme() == scheme;
}

QString OwnPages::addressToShow(const QUrl &address)
{
    if (const std::optional<QUrl> site = siteOf(address))
        return site->toString(QUrl::FullyEncoded);
    return isOwnAddress(address) || StartPage::isNear(address) ? QString() : address.toString();
}

QString OwnPages::titleToShow(const QString &title)
{
    // What the engine says for a page without a title.
    if (StartPage::isNear(QUrl(title)) && !title.contains(u' '))
        return {};
    // Not a page that is called "Wakaba: a word".
    if (!title.startsWith(scheme + u':') || title.contains(u' '))
        return title;
    const std::optional<QUrl> site = siteOf(QUrl(title));
    return site ? site->host() : QString();
}

void OwnPages::setSites(std::shared_ptr<const SiteGate> sites,
                        std::shared_ptr<const StartPage> startPage)
{
    m_answers = new OwnPageAnswers(std::move(sites), std::move(startPage));
}

int OwnPages::stepsBack(const QList<QUrl> &history, bool fromHere,
                        const std::function<bool(const QUrl &)> &counts)
{
    for (qsizetype i = history.size() - 1; i >= 0; --i) {
        const QUrl &address = history.at(i);
        if (const std::optional<QUrl> site = siteOf(address)) {
            if (!closedSite(address) && i > 0 && history.at(i - 1) == *site)
                --i;
            continue;
        }
        const bool isHere = i == history.size() - 1;
        // A new tab begins with an empty page.
        const bool isPage = !address.isEmpty() && address.scheme() != "about"_L1;
        if (isPage && (!isHere || fromHere) && (isOwnAddress(address) || counts(address)))
            return int(history.size() - 1 - i) + (fromHere ? 1 : 0);
    }
    return 0;
}

bool OwnPages::isForSites(const QUrl &address)
{
    return !isOwnAddress(address) && !StartPage::isNear(address) && address.host() != backHost
            && address.host() != placeHost;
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
    ++m_question;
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
    if (isSameDocument(address, wayBack(m_offer.mark))) {
        m_callbacks.wentBack();
        return true;
    }
    for (qsizetype i = 0; i < m_offer.places.size(); ++i) {
        if (isSameDocument(address, wayTo(i, m_offer.mark))) {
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
    // The kid came back to a page about a problem, or wants to see it again. By now the site may
    // answer, or open.
    const std::optional<QUrl> about = m_coming ? std::nullopt : siteOf(address);
    if (about && m_answers->mayShow(*about) == SiteAnswer::Opens) {
        m_callbacks.followed(*about);
        return false;
    }
    const std::optional<QUrl> site = closedSite(address);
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
        setShown(isOwnAddress(address), false);
        return false;
    }
    m_newest.reset();
    m_underWay = false;
    giveUp();
    m_answers->pageArrived(address);
    m_refusal = m_answers->refusalAt(address);
    const bool isOwn = isOwnAddress(address);
    if (!isOwn)
        setAttempts({}, {});
    setShown(isOwn, false);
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
    if ((m_coming && !m_redirecting) || isOwnAddress(address)) {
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
    // Alloy says the same when what the site has stored is damaged, and when a firewall refuses.
    if (problem == ERR_NETWORK_ACCESS_DENIED && !linkTarget(address).isEmpty()) {
        m_coming = true;
        m_callbacks.damageAsked(address, [this, question = m_question, address](bool isDamaged) {
            // Not when the kid is somewhere else by now.
            if (question == m_question)
                show(isDamaged ? LocalPage::Damaged : LocalPage::NoAnswer, address);
        });
    } else if (page && !linkTarget(address).isEmpty()) {
        show(*page, address);
    } else {
        setShown(false, true);
        m_callbacks.engineSaid(address);
    }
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
    m_html = localPage(page, {.address = address});
    m_coming = true;
    m_callbacks.load(addressOf(page, address));
}

} // namespace wakaba
