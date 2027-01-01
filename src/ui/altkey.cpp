// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "altkey.h"

#include "heldkeys.h"

#include <utility>

namespace wakaba {

AltKey::~AltKey()
{
    if (m_keys)
        m_keys->leaveAlt();
}

void AltKey::setWatching(bool watching)
{
    if (std::exchange(m_watching, watching) == watching)
        return;
    if (watching) {
        m_keys = &HeldKeys::instance();
        m_keys->takeAlt();
        m_keys->look();
        connect(m_keys, &HeldKeys::changed, this, &AltKey::update);
        update();
    } else if (m_keys) {
        m_keys->disconnect(this);
        m_keys->leaveAlt();
        m_keys.clear();
    }
    emit watchingChanged();
}

void AltKey::update()
{
    const bool held = m_keys->isAltHeld();
    if (std::exchange(m_held, held) != held)
        emit heldChanged();
}

} // namespace wakaba
