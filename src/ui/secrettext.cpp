// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "secrettext.h"

#include <QTextBoundaryFinder>

#include <atomic>
#include <utility>

namespace wakaba {

void overwrite(QString &text)
{
    if (text.isDetached()) {
        // Compilers leave out ordinary writes to memory that nobody reads afterwards.
        volatile char16_t *units = reinterpret_cast<char16_t *>(text.data());
        for (qsizetype i = 0; i < text.size(); ++i)
            units[i] = 0;
        std::atomic_signal_fence(std::memory_order_seq_cst);
    }
    text.clear();
}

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

void SecretText::replace(int start, int end, QStringView text)
{
    const QStringView before = m_text;
    QString whole;
    // All at once, because a string that grows leaves its old memory as it is.
    whole.reserve(before.size() - (end - start) + text.size());
    whole.append(before.first(start));
    whole.append(text);
    whole.append(before.sliced(end));
    overwrite(m_text);
    m_text = std::move(whole);
    m_cursor = m_anchor = start + int(text.size());
}

void SecretText::insert(const QString &text)
{
    QString added;
    added.reserve(text.size());
    for (const QChar letter : text) {
        if (letter.category() != QChar::Other_Control
            && letter.category() != QChar::Separator_Line
            && letter.category() != QChar::Separator_Paragraph)
            added += letter;
    }
    if (!added.isEmpty())
        replace(selectionStart(), selectionEnd(), added);
    overwrite(added);
}

void SecretText::commit(const QString &text, int replacementStart, int replacementLength)
{
    if (selectionStart() != selectionEnd())
        replace(selectionStart(), selectionEnd(), {});
    const int insertion = m_cursor;
    const qint64 start = qint64(m_cursor) + replacementStart;
    const qint64 end = start + qMax(0, replacementLength);
    moveTo(int(qBound(qint64(0), start, qint64(m_text.size()))), false);
    moveTo(int(qBound(qint64(0), end, qint64(m_text.size()))), true);
    const int removedBefore =
            qBound(selectionStart(), insertion, selectionEnd()) - selectionStart();
    if (selectionStart() != selectionEnd())
        replace(selectionStart(), selectionEnd(), {});
    insert(text);
    if (text.isEmpty())
        moveTo(insertion - removedBefore, false);
}

void SecretText::removeBefore()
{
    if (m_cursor == m_anchor)
        m_anchor = previous(m_cursor);
    replace(selectionStart(), selectionEnd(), {});
}

void SecretText::removeAfter()
{
    if (m_cursor == m_anchor)
        m_anchor = next(m_cursor);
    replace(selectionStart(), selectionEnd(), {});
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
    position = qBound(0, position, int(m_text.size()));
    if (shown)
        return position;
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, m_text);
    int letters = 0;
    for (int at = 0; at < position; at = int(finder.toNextBoundary()))
        ++letters;
    return letters;
}

int SecretText::fromDisplay(int position, bool shown) const
{
    if (shown)
        return qBound(0, position, int(m_text.size()));
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, m_text);
    int at = 0;
    for (int letters = 0; letters < position && at < m_text.size(); ++letters)
        at = int(finder.toNextBoundary());
    return at;
}

Password SecretText::take()
{
    m_cursor = m_anchor = 0;
    return Password::take(m_text);
}

void SecretText::wipe()
{
    overwrite(m_text);
    m_cursor = m_anchor = 0;
}

} // namespace wakaba
