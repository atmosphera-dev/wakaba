// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QUrl>

namespace wakaba {

// A page wants to open another page: with a script, with a link that asks for a new
// window, or because the user clicked a link with Ctrl or the middle button.
//
// It is only valid while PageView::popupAsked() is being answered.
struct PopupRequest
{
    struct Native;

    // Can be empty: some pages open an empty one and write into it.
    QUrl address;
    // Whether the user did something for it, and not the page by itself.
    bool byUser = false;
    // Whether the page asks for a window of a certain size, as for signing in.
    bool sized = false;
    // Whether the user wants to stay where they are.
    bool background = false;
    // For PageView::adopt(). Null for a clicked link, which is a visit of its own.
    Native *native = nullptr;
};

} // namespace wakaba
