// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "editsteps.h"

#include <algorithm>
#include <utility>

namespace wakaba {

// A null text and an empty one are different values here.
static bool isSameValue(const QString &a, const QString &b)
{
    return a.isNull() == b.isNull() && a == b;
}

EditSteps::EditSteps(std::function<bool(int element)> isThere, QObject *parent)
    : QObject(parent), m_isThere(std::move(isThere))
{
}

bool EditSteps::changed(int element, const QString &place, const QString &before,
                        const QString &after, Restore restore)
{
    const bool goesOn = m_open && !m_steps.isEmpty() && m_steps.last().element == element
            && m_steps.last().place == place;
    if (!goesOn)
        m_steps.append({element, place, before, std::move(restore)});
    m_open = true;
    if (isSameValue(m_steps.last().before, after)) {
        m_steps.removeLast();
        m_open = false;
    }
    lookAgain();
    return !goesOn;
}

bool EditSteps::canUndo() const
{
    return std::ranges::any_of(m_steps,
                               [this](const Step &step) { return m_isThere(step.element); });
}

void EditSteps::undo()
{
    m_open = false;
    while (!m_steps.isEmpty()) {
        const Step step = m_steps.takeLast();
        if (m_isThere(step.element)) {
            step.restore(step.before);
            break;
        }
    }
    lookAgain();
}

void EditSteps::clear()
{
    m_steps.clear();
    m_open = false;
    lookAgain();
}

void EditSteps::lookAgain()
{
    if (std::exchange(m_couldUndo, canUndo()) != m_couldUndo)
        emit canUndoChanged();
}

} // namespace wakaba
