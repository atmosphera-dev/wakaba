// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "addressinput.h"

#include <QUrl>

namespace wakaba {

// Where to look for the page that an address names.
struct AddressAttempts
{
    QUrl first;
    // Only when no connection to the first is possible. Empty when there is no other.
    QUrl otherwise = {};

    bool operator==(const AddressAttempts &) const = default;
};

// A typed scheme is taken as it is. Without one, names with a dot are tried with https
// first. Names of one part, IP addresses and localhost are computers at home, which rarely
// have a certificate: http first.
AddressAttempts addressesToTry(const Address &address);

// The same for a profile that knows names in .home as computers at home. They have no certificate
// that counts anywhere, so https isn't tried unless somebody typed it, or its port.
AddressAttempts withHomeDomains(const AddressAttempts &attempts);

} // namespace wakaba
