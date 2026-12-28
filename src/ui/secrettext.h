// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "password.h"

#include <QString>
#include <QStringView>

namespace wakaba {

// Empties the string. Its memory is overwritten, unless another string shares it.
void overwrite(QString &text);

// A text that is being typed and shown as dots, with its cursor and selection.
// Positions are between letters, counted in QChars. There is no undo, and what is
// removed is overwritten in memory where that is possible.
class SecretText
{
public:
    ~SecretText() { wipe(); }

    bool isEmpty() const { return m_text.isEmpty(); }
    int cursor() const { return m_cursor; }
    int selectionStart() const { return qMin(m_cursor, m_anchor); }
    int selectionEnd() const { return qMax(m_cursor, m_anchor); }

    bool operator==(const SecretText &other) const { return m_text == other.m_text; }

    // Replaces the selection. Line breaks and other control characters are left out.
    void insert(const QString &text);
    // Qt input-method offsets are UTF-16 positions relative to the insertion point,
    // after removing the active selection. An empty commit may still remove text.
    void commit(const QString &text, int replacementStart, int replacementLength);
    // These remove the selection, or without one the letter beside the cursor.
    void removeBefore();
    void removeAfter();

    // Moves the cursor; selecting keeps the other end of the selection.
    void moveTo(int position, bool selecting);
    void movePrevious(bool selecting);
    void moveNext(bool selecting);
    void moveToStart(bool selecting) { moveTo(0, selecting); }
    void moveToEnd(bool selecting) { moveTo(int(m_text.size()), selecting); }
    void selectAll();

    // What is shown: the text itself, or one dot for each letter.
    QString display(bool shown) const;
    // Converts between positions in the text and in what is shown.
    int toDisplay(int position, bool shown) const;
    int fromDisplay(int position, bool shown) const;

    // Gives the text away and keeps nothing of it.
    Password take();
    void wipe();

private:
    int previous(int position) const;
    int next(int position) const;
    // Puts text in place of what is between start and end, and the cursor after it.
    void replace(int start, int end, QStringView text);

    QString m_text;
    int m_cursor = 0;
    int m_anchor = 0;
};

} // namespace wakaba
