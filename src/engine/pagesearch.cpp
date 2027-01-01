// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pagesearch.h"

#include <utility>

namespace wakaba {

PageSearch::PageSearch(Actions actions, QObject *parent)
    : QObject(parent), m_actions(std::move(actions))
{
}

void PageSearch::setWords(const QString &words)
{
    if (!m_active || m_words == words)
        return;
    m_words = words;
    m_finished = false;
    m_isOutdated = false;
    if (words.isEmpty()) {
        forgetPlaces();
        m_actions.stop();
    } else {
        m_actions.find(words, true);
    }
    emit changed();
}

bool PageSearch::begin()
{
    if (!m_actions.isPossible())
        return false;
    if (!std::exchange(m_active, true))
        emit changed();
    emit begun();
    return true;
}

void PageSearch::next()
{
    go(true);
}

void PageSearch::previous()
{
    go(false);
}

void PageSearch::go(bool forward)
{
    if (m_words.isEmpty()) {
        begin();
        return;
    }
    if (std::exchange(m_isOutdated, false))
        m_actions.restart(m_words);
    m_actions.find(m_words, forward);
}

void PageSearch::end()
{
    if (!std::exchange(m_active, false))
        return;
    m_words.clear();
    forgetPlaces();
    m_actions.stop();
    emit changed();
}

void PageSearch::found(int count, int current, bool isLast)
{
    // Without words nobody waits for an answer any more.
    if (m_words.isEmpty())
        return;
    m_count = count;
    m_current = count > 0 ? current : 0;
    m_finished = isLast;
    emit changed();
}

void PageSearch::forgetPlaces()
{
    m_count = 0;
    m_current = 0;
    m_finished = false;
}

} // namespace wakaba
