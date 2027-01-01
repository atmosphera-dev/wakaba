// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

namespace wakaba {

enum class PopupAction {
    OpenTab,
    // A tab that remembers which tab opened it.
    OpenLinkedTab,
    Block,
};

PopupAction decidePopup(bool userGesture, bool hasSize);

bool showBlockedNotice(PopupAction action, bool noticesEnabled);

} // namespace wakaba
