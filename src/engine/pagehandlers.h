// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "include/cef_jsdialog_handler.h"

namespace wakaba {

class PageDialogs;

// These pass Alloy's questions on. Alloy can keep a handler longer than the page view
// exists; without somebody to ask, a page gets no answer and may be left.
CefRefPtr<CefJSDialogHandler> handlerFor(PageDialogs *dialogs);

} // namespace wakaba
