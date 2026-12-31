// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "siterules.h"

#include "addressinput.h"

#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkCookie>
#include <QNetworkCookieJar>
#include <QRegularExpression>

#include <algorithm>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

QString withoutLastDot(QString host)
{
    if (host.endsWith(u'.'))
        host.chop(1);
    return host;
}

QString hostOf(const QUrl &address)
{
    return withoutLastDot(address.host(QUrl::FullyEncoded).toLower());
}

// What an address of this kind is about. A page can make a "blob:" for itself.
QUrl withoutWrapping(QUrl address)
{
    while (address.scheme() == "blob"_L1 || address.scheme() == "filesystem"_L1
           || address.scheme() == "view-source"_L1)
        address = QUrl::fromEncoded(address.toEncoded(QUrl::RemoveScheme));
    return address;
}

// Like "about:blank" or "data:". An address that makes no sense here is none of these: the
// engine may know better.
bool isAboutNoSite(const QUrl &address)
{
    const QString scheme = address.scheme();
    return address.isEmpty()
            || (address.isValid() && scheme != "http"_L1 && scheme != "https"_L1
                && scheme != "ws"_L1 && scheme != "wss"_L1);
}

bool names(const QString &site, const QString &host)
{
    const qsizetype before = host.size() - site.size();
    return host.endsWith(site) && (before == 0 || host.at(before - 1) == u'.');
}

// How long the longest name is that fits, or 0.
qsizetype fit(const QStringList &sites, const QString &host)
{
    qsizetype longest = 0;
    for (const QString &site : sites) {
        if (names(site, host))
            longest = std::max(longest, site.size());
    }
    return longest;
}

std::optional<QStringList> sitesIn(const QJsonValue &value)
{
    if (!value.isArray())
        return std::nullopt;
    QStringList sites;
    for (const QJsonValue &item : value.toArray()) {
        // Only what siteFromText() has made. Something else would never fit anything.
        const QString site = item.toString();
        if (site.isEmpty() || siteFromText(site) != site)
            return std::nullopt;
        sites << site;
    }
    return sites;
}

// Whether anybody can register a name below this one. Qt has the list of these for cookies: they
// can't be for all sites with such an ending.
bool isPublicEnding(const QString &site)
{
    class Rules : public QNetworkCookieJar
    {
    public:
        using QNetworkCookieJar::validateCookie;
    };
    // Qt compares names the way it shows them.
    const QUrl below(u"https://below.%1/"_s.arg(site));
    QNetworkCookie forAll("a", "b");
    forAll.setDomain(below.host().mid(u"below"_s.size()));
    return !Rules().validateCookie(forAll, below);
}

} // namespace

std::optional<QString> siteFromText(QStringView text)
{
    QString typed = text.trimmed().toString();
    static const QRegularExpression ipv6(u"^([0-9a-f.]*:[0-9a-f.]*:[0-9a-f:.]*)$"_s,
                                         QRegularExpression::CaseInsensitiveOption);
    typed.replace(ipv6, u"[\\1]"_s);
    // The dot at the end of a name is right, but nobody types it into the address row.
    static const QRegularExpression lastDot(
            uR"(^((?:[a-z][a-z0-9+.-]*://)?[^/?#:\[]+)\.(?=[/?#:]|$))"_s,
            QRegularExpression::CaseInsensitiveOption);
    typed.replace(lastDot, u"\\1"_s);
    const AddressResult result = parseAddress(typed);
    const auto *address = std::get_if<Address>(&result);
    if (!address)
        return std::nullopt;
    const QString host = hostOf(address->url);
    return host.isEmpty() ? std::nullopt : std::optional(host);
}

bool isWholeSite(const QString &site)
{
    // An address by number means itself.
    if (site == "localhost"_L1 || !QHostAddress(site).isNull())
        return true;
    return site.contains(u'.') && !isPublicEnding(site);
}

QString siteToShow(const QString &site)
{
    // IPv6 is no name.
    return site.contains(u':') ? site : QUrl::fromAce(site.toLatin1());
}

void SiteLists::block(const QString &site)
{
    remove(site);
    blocked << site;
}

void SiteLists::allow(const QString &site)
{
    remove(site);
    allowed << site;
}

void SiteLists::remove(const QString &site)
{
    blocked.removeAll(site);
    allowed.removeAll(site);
}

QString siteListsToText(const SiteLists &lists)
{
    if (!lists.areReadable())
        return lists.unreadable;
    const QJsonObject object{{u"blocked"_s, QJsonArray::fromStringList(lists.blocked)},
                             {u"allowed"_s, QJsonArray::fromStringList(lists.allowed)}};
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

SiteLists siteListsFromText(const QString &text)
{
    const QJsonObject object = QJsonDocument::fromJson(text.toUtf8()).object();
    const auto blocked = sitesIn(object.value("blocked"_L1));
    const auto allowed = sitesIn(object.value("allowed"_L1));
    // Something unknown in there may be a rule, too.
    if (!blocked || !allowed || object.size() != 2)
        return {.unreadable = text.isEmpty() ? u"?"_s : text};
    return {.blocked = *blocked, .allowed = *allowed};
}

SiteAnswer answerForPage(const SiteLists &lists, const QUrl &address)
{
    const SiteAnswer part = answerForPart(lists, address);
    if (part != SiteAnswer::Opens || lists.allowed.isEmpty())
        return part;
    const QUrl page = withoutWrapping(address);
    return isAboutNoSite(page) || fit(lists.allowed, hostOf(page)) > 0 ? SiteAnswer::Opens
                                                                       : SiteAnswer::NotAllowed;
}

SiteAnswer answerForPart(const SiteLists &lists, const QUrl &address)
{
    const QUrl wanted = withoutWrapping(address);
    if (isAboutNoSite(wanted))
        return SiteAnswer::Opens;
    if (!lists.areReadable())
        return SiteAnswer::Unknown;
    if (lists.blocked.isEmpty())
        return SiteAnswer::Opens;
    const QString host = hostOf(wanted);
    if (host.isEmpty())
        return SiteAnswer::Blocked;
    const qsizetype blocked = fit(lists.blocked, host);
    return blocked > 0 && blocked >= fit(lists.allowed, host) ? SiteAnswer::Blocked
                                                              : SiteAnswer::Opens;
}

QStringList sitesWithoutExceptions(const SiteLists &lists)
{
    QStringList sites = lists.blocked;
    sites.removeIf([&](const QString &blocked) {
        return std::any_of(lists.allowed.cbegin(), lists.allowed.cend(),
                           [&](const QString &allowed) { return names(blocked, allowed); });
    });
    return sites;
}

QString socketFilters(const SiteLists &lists)
{
    QStringList filters;
    for (const QString &site : lists.blocked) {
        // Otherwise the exception for the site above it would count.
        const bool isBelow = fit(lists.allowed, site) > 0;
        filters << u"||%1^$websocket%2"_s.arg(site, isBelow ? u",important"_s : QString());
    }
    for (const QString &site : lists.allowed) {
        // An exception holds against ad lists as well, so there is none without a need.
        if (fit(lists.blocked, site) > 0)
            filters << u"@@||%1^$websocket"_s.arg(site);
    }
    return filters.join(u'\n');
}

} // namespace wakaba
