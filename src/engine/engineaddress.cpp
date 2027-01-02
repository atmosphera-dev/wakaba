// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "engineaddress.h"

#include "include/cef_parser.h"

namespace wakaba {

QUrl engineAddress(const QUrl &address)
{
    // CEF ends the program when it is asked about nothing.
    if (address.isEmpty())
        return address;
    CefURLParts parts;
    if (!CefParseURL(address.toEncoded().toStdString(), parts))
        return address;
    return QUrl::fromEncoded(CefString(&parts.spec).ToString().c_str());
}

bool isSameDocument(const QUrl &a, const QUrl &b)
{
    return engineAddress(a).matches(engineAddress(b), QUrl::RemoveFragment);
}

} // namespace wakaba
