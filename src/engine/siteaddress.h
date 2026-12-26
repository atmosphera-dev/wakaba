// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

namespace wakaba {

// An address at a site of the site records, which are named by domain, by IPv4
// address, or by IPv6 address with or without brackets.
QString addressOfSite(const QString &site);

} // namespace wakaba
