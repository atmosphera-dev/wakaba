// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "popuppolicy.h"

namespace wakaba {

PopupAction decidePopup(bool userGesture, bool hasSize)
{
    if (!userGesture)
        return PopupAction::Block;
    return hasSize ? PopupAction::OpenLinkedTab : PopupAction::OpenTab;
}

bool showBlockedNotice(PopupAction action, bool noticesEnabled)
{
    return noticesEnabled && action == PopupAction::Block;
}

} // namespace wakaba
