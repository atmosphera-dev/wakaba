// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "sourcelines.h"

#include <QList>
#include <QString>

// The rows as plain text, two spaces for each step of indent. Folds are in [ ].
inline QString sourceText(const QList<wakaba::SourceRow> &rows)
{
    QString text;
    for (const wakaba::SourceRow &row : rows) {
        text += QString(row.indent * 2, u' ');
        for (const wakaba::SourceSpan &span : row.spans) {
            const bool fold = span.kind == wakaba::SourceSpan::Fold;
            text += fold ? u'[' + span.text + u']' : span.text;
        }
        text += u'\n';
    }
    return text;
}
