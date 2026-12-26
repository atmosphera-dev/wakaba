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

bool AddressEntry::open(const QString &text, PageView *view) const
{
    const auto address = webAddress(text);
    if (address)
        view->open(address->first, address->otherwise);
    return address.has_value();
}

} // namespace wakaba
