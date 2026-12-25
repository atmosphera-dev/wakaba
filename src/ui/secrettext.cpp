// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "secrettext.h"

#include <QTextBoundaryFinder>

#include <utility>

namespace wakaba {

namespace {

void overwrite(QString &text)
{
    text.fill(QChar(0));
    text.clear();
}

} // namespace

int SecretText::previous(int position) const
{
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, m_text);
    finder.setPosition(position);
    return qMax(0, int(finder.toPreviousBoundary()));
}

int SecretText::next(int position) const
{
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, m_text);
    finder.setPosition(position);
    const int found = int(finder.toNextBoundary());
    return found < 0 ? int(m_text.size()) : found;
}

void SecretText::removeRange(int start, int end)
{
    QString rest = m_text.left(start) + m_text.mid(end);
    overwrite(m_text);
    m_text = std::move(rest);
    m_cursor = m_anchor = start;
}

void SecretText::insert(const QString &text)
{
    QString added;
    for (const QChar letter : text) {
        if (letter.category() != QChar::Other_Control)
            added += letter;
    }
    if (added.isEmpty())
        return;
    const int start = selectionStart();
    QString whole = m_text.left(start) + added + m_text.mid(selectionEnd());
    overwrite(m_text);
    m_text = std::move(whole);
    m_cursor = m_anchor = start + int(added.size());
    overwrite(added);
}

void SecretText::removeBefore()
{
    if (m_cursor == m_anchor)
        m_anchor = previous(m_cursor);
    removeRange(selectionStart(), selectionEnd());
}

void SecretText::removeAfter()
{
    if (m_cursor == m_anchor)
        m_anchor = next(m_cursor);
    removeRange(selectionStart(), selectionEnd());
}

void SecretText::moveTo(int position, bool selecting)
{
    m_cursor = qBound(0, position, int(m_text.size()));
    if (!selecting)
        m_anchor = m_cursor;
}

void SecretText::movePrevious(bool selecting)
{
    const bool leaves = !selecting && m_cursor != m_anchor;
    moveTo(leaves ? selectionStart() : previous(m_cursor), selecting);
}

void SecretText::moveNext(bool selecting)
{
    const bool leaves = !selecting && m_cursor != m_anchor;
    moveTo(leaves ? selectionEnd() : next(m_cursor), selecting);
}

void SecretText::selectAll()
{
    m_anchor = 0;
    m_cursor = int(m_text.size());
}

QString SecretText::display(bool shown) const
{
    return shown ? m_text : QString(toDisplay(int(m_text.size()), false), QChar(0x2022));
}

int SecretText::toDisplay(int position, bool shown) const
{
    if (shown)
        return position;
    int letters = 0;
    for (int at = 0; at < position; at = next(at))
        ++letters;
    return letters;
}

int SecretText::fromDisplay(int position, bool shown) const
{
    if (shown)
        return qBound(0, position, int(m_text.size()));
    int at = 0;
    for (int letters = 0; letters < position && at < m_text.size(); ++letters)
        at = next(at);
    return at;
}

QString SecretText::take()
{
    m_cursor = m_anchor = 0;
    return std::exchange(m_text, {});
}

void SecretText::wipe()
{
    overwrite(m_text);
    m_cursor = m_anchor = 0;
}

} // namespace wakaba
