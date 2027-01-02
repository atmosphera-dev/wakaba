// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "addressattempts.h"

#include <QString>

#include <algorithm>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

// Browsers read every host that ends in a number as an IPv4 address.
bool isIpAddress(const QString &host)
{
    const QString last = host.section(u'.', -1);
    return host.contains(u':')
            || (!last.isEmpty() && std::all_of(last.cbegin(), last.cend(), [](QChar c) {
                   return c >= u'0' && c <= u'9';
               }));
}

bool isLocalhost(const QString &host)
{
    return host.section(u'.', -1).compare("localhost"_L1, Qt::CaseInsensitive) == 0;
}

bool isHomeDomain(const QString &host)
{
    return host.endsWith(".home"_L1, Qt::CaseInsensitive);
}

bool isSecureFirst(const QUrl &url)
{
    // These two say it themselves.
    if (url.port() == 443)
        return true;
    if (url.port() == 80)
        return false;
    const QString host = url.host();
    return host.contains(u'.') && !isIpAddress(host) && !isLocalhost(host);
}

} // namespace

AddressAttempts addressesToTry(const Address &address)
{
    if (address.schemeWasTyped)
        return {.first = address.url};
    QUrl http = address.url;
    http.setScheme(u"http"_s);
    QUrl https = address.url;
    https.setScheme(u"https"_s);
    return isSecureFirst(address.url) ? AddressAttempts{.first = https, .otherwise = http}
                                      : AddressAttempts{.first = http, .otherwise = https};
}

AddressAttempts withHomeDomains(const AddressAttempts &attempts)
{
    const bool wasSchemeTyped = attempts.otherwise.isEmpty();
    if (wasSchemeTyped || !isHomeDomain(attempts.first.host()) || attempts.first.port() == 443)
        return attempts;
    QUrl http = attempts.first;
    http.setScheme(u"http"_s);
    return {.first = http};
}

} // namespace wakaba
