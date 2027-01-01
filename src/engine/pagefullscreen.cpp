// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pagefullscreen.h"

#include <utility>

namespace wakaba {

PageFullScreen::PageFullScreen(Actions actions, QObject *parent)
    : QObject(parent), m_actions(std::move(actions))
{
}

void PageFullScreen::pageChanged(bool full)
{
    if (!full) {
        end();
        return;
    }
    // One for each click, as with other pages that it opens.
    if (!std::exchange(m_wasUsed, false) || !m_actions.isPossible()) {
        m_actions.leave();
        return;
    }
    m_active = true;
    m_site = m_actions.site();
    emit changed();
    emit entered();
}

void PageFullScreen::leave()
{
    if (!m_active)
        return;
    // First here: nobody waits for the page.
    end();
    m_actions.leave();
}

void PageFullScreen::end()
{
    if (!std::exchange(m_active, false))
        return;
    m_site.clear();
    emit changed();
}

} // namespace wakaba
