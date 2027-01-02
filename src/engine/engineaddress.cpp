// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "engineaddress.h"

#include "include/cef_parser.h"

namespace wakaba {

QUrl engineAddress(const QUrl &address)
{
    // Empty also for an address that Qt refuses. CEF may end the program when asked about nothing.
    const std::string text = address.toEncoded().toStdString();
    CefURLParts parts;
    if (text.empty() || !CefParseURL(text, parts))
        return address;
    return QUrl::fromEncoded(CefString(&parts.spec).ToString().c_str());
}

bool isSameDocument(const QUrl &a, const QUrl &b)
{
    return engineAddress(a).matches(engineAddress(b), QUrl::RemoveFragment);
}

} // namespace wakaba
