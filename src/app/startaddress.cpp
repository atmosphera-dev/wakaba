// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "startaddress.h"

#include "addressinput.h"

namespace wakaba {

std::optional<QUrl> startAddress(const QStringList &arguments)
{
    if (arguments.isEmpty())
        return QUrl();
    if (arguments.size() > 1)
        return std::nullopt;

    const AddressResult result = parseAddress(arguments.front());
    const auto *address = std::get_if<Address>(&result);
    if (!address)
        return std::nullopt;
    // Other schemes would reach the engine's internal pages and local files.
    const QString scheme = address->url.scheme();
    if (scheme != u"http" && scheme != u"https")
        return std::nullopt;
    return address->url;
}

} // namespace wakaba
