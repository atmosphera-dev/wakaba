// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "siteaddress.h"

using namespace Qt::StringLiterals;

namespace wakaba {

QString addressOfSite(const QString &site)
{
    const bool needsBrackets = site.contains(u':') && !site.startsWith(u'[');
    return "https://"_L1 + (needsBrackets ? u'[' + site + u']' : site) + u'/';
}

} // namespace wakaba
