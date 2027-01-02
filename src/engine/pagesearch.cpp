// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pagesearch.h"

#include <cstdlib>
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
    m_steps = 0;
    if (words.isEmpty()) {
        forgetPlaces();
        m_actions.stop();
    } else {
        find();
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
    go(1);
}

void PageSearch::previous()
{
    go(-1);
}

void PageSearch::go(int steps)
{
    if (m_words.isEmpty()) {
        begin();
        return;
    }
    m_steps += steps;
    if (m_isSearching)
        return;
    if (m_isOutdated)
        find();
    else
        takeSteps();
}

void PageSearch::find()
{
    m_isOutdated = false;
    m_isSearching = true;
    m_actions.find(m_words);
}

void PageSearch::takeSteps()
{
    const int steps = std::exchange(m_steps, 0);
    for (int i = 0; i < std::abs(steps); ++i)
        m_actions.step(steps > 0);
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
    if (isLast)
        m_isSearching = false;
    // The place where the steps lead is the one to tell.
    if (m_steps != 0 && count > 0) {
        if (isLast)
            takeSteps();
        return;
    }
    if (isLast)
        m_steps = 0;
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
    m_isSearching = false;
    m_steps = 0;
}

} // namespace wakaba
