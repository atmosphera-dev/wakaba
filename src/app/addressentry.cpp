// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "addressentry.h"

#include "addressinput.h"

namespace wakaba {

std::optional<AddressAttempts> webAddress(const QString &text)
{
    const AddressResult result = parseAddress(text);
    const auto *address = std::get_if<Address>(&result);
    if (!address)
        return std::nullopt;
    const QString scheme = address->url.scheme();
    if (scheme != u"http" && scheme != u"https")
        return std::nullopt;
    return addressesToTry(*address);
}

bool AddressEntry::open(const QString &text, bool homeDomains, PageView *view) const
{
    const auto address = webAddress(text);
    if (address)
        openAttempts(address->first, address->otherwise, homeDomains, view);
    return address.has_value();
}

void AddressEntry::openAttempts(const QUrl &first, const QUrl &otherwise, bool homeDomains,
                                PageView *view) const
{
    const AddressAttempts asked{.first = first, .otherwise = otherwise};
    const AddressAttempts attempts = homeDomains ? withHomeDomains(asked) : asked;
    view->open(attempts.first, attempts.otherwise);
}

} // namespace wakaba
