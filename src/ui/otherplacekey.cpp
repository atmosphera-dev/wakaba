// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "otherplacekey.h"

#include "heldkeys.h"

#include <utility>

namespace wakaba {

OtherPlaceKey::OtherPlaceKey(QObject *parent) : QObject(parent)
{
    connect(&HeldKeys::instance(), &HeldKeys::changed, this, &OtherPlaceKey::update);
    update();
}

void OtherPlaceKey::update()
{
    const bool held = HeldKeys::instance().isAnyHeld();
    if (std::exchange(m_held, held) != held)
        emit heldChanged();
}

} // namespace wakaba
