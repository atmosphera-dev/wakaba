// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profilehandle.h"

#include <QList>

#include <algorithm>

namespace wakaba {

namespace {

bool isAllowed(char32_t character)
{
    switch (QChar::category(character)) {
    case QChar::Other_Control:
    case QChar::Separator_Line:
    case QChar::Separator_Paragraph:
        return false;
    default:
        break;
    }
    // Embeddings, overrides and isolates would also turn what is shown after the handle.
    return !(character >= 0x202a && character <= 0x202e)
            && !(character >= 0x2066 && character <= 0x2069);
}

bool isVisible(char32_t character)
{
    switch (QChar::category(character)) {
    case QChar::Mark_NonSpacing:
    case QChar::Mark_SpacingCombining:
    case QChar::Mark_Enclosing:
    case QChar::Separator_Space:
    case QChar::Other_Format:
        return false;
    default:
        return true;
    }
}

// Of a text without space around it. Characters that can't be there are named first,
// because nothing else helps against them.
HandleProblem problemOf(const QString &text)
{
    if (!text.isValidUtf16())
        return HandleProblem::Unusable;
    const QList<uint> characters = text.toUcs4();
    if (!std::all_of(characters.begin(), characters.end(), isAllowed))
        return HandleProblem::Unusable;
    if (!std::any_of(characters.begin(), characters.end(), isVisible))
        return HandleProblem::Empty;
    return characters.size() > longestHandle ? HandleProblem::TooLong : HandleProblem::None;
}

QString withoutCase(const QString &handle)
{
    return handle.toCaseFolded().normalized(QString::NormalizationForm_C);
}

} // namespace

std::optional<QString> cleanHandle(const QString &text, HandleProblem *problem)
{
    const QString handle = text.trimmed().normalized(QString::NormalizationForm_C);
    const HandleProblem found = problemOf(handle);
    if (problem)
        *problem = found;
    return found == HandleProblem::None ? std::optional(handle) : std::nullopt;
}

bool isSameHandle(const QString &a, const QString &b)
{
    return withoutCase(a) == withoutCase(b);
}

} // namespace wakaba
