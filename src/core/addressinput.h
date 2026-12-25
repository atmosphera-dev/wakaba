// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QStringView>
#include <QUrl>

#include <variant>

namespace wakaba {

struct NotAnAddress
{
};

struct Address
{
    QUrl url;
    // When false, the http scheme in url is only a placeholder.
    bool schemeWasTyped = false;
};

using AddressResult = std::variant<NotAnAddress, Address>;

// Decides whether text typed by the user is an address. Only the syntax counts:
// a single word is a valid host name, text with spaces inside is never an address.
AddressResult parseAddress(QStringView text);

} // namespace wakaba
