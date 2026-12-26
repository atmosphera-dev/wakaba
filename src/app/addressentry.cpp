// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "addressentry.h"

#include "addressinput.h"

namespace wakaba {

std::optional<QUrl> webAddress(const QString &text)
{
    const AddressResult result = parseAddress(text);
    const auto *address = std::get_if<Address>(&result);
    if (!address)
        return std::nullopt;
    const QString scheme = address->url.scheme();
    if (scheme != u"http" && scheme != u"https")
        return std::nullopt;
    return address->url;
}

QUrl AddressEntry::read(const QString &text) const
{
    return webAddress(text).value_or(QUrl());
}

} // namespace wakaba
