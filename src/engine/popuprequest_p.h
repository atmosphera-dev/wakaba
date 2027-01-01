// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "pageclient.h"
#include "popuprequest.h"

namespace wakaba {

struct PopupRequest::Native
{
    // Who answers for the new page. Null as long as no view took it.
    CefRefPtr<PageClient> client;
};

} // namespace wakaba
