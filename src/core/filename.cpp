// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "filename.h"

#include <QRegularExpression>
#include <QTextBoundaryFinder>

#include <algorithm>
#include <array>

using namespace Qt::StringLiterals;

namespace wakaba {

namespace {

// Disks take 255 bytes. The rest is for a number.
constexpr qsizetype maximumBytes = 200;
// What is longer isn't an ending but part of the name.
constexpr qsizetype maximumEndingBytes = 20;

enum class Kind {
    Ordinary,
    // Shows as a gap.
    Blank,
    // Separates folders, looks as if it did, or isn't allowed on some disks.
    Forbidden,
    // Doesn't show, or changes how its neighbors show.
    Invisible,
};

template <typename Characters>
bool isOneOf(const Characters &characters, char32_t character)
{
    return std::ranges::find(characters, character) != characters.end();
}

bool isBetween(char32_t character, char32_t first, char32_t last)
{
    return first <= character && character <= last;
}

Kind kindOf(char32_t character)
{
    static constexpr auto blanks = std::to_array<char32_t>({
            '\t', '\n', '\v', '\f', '\r', 0x85,
            0x2800, // an empty Braille cell
    });
    static constexpr auto forbidden = std::to_array<char32_t>({
            '/',
            '\\',
            ':',
            '*',
            '?',
            '"',
            '<',
            '>',
            '|',
            // Look like a slash or a backslash.
            0x2044,
            0x2215,
            0x2216,
            0x29f5,
            0x29f8,
            0x29f9,
            0xfe68,
            0xff0f,
            0xff3c,
    });
    // Not marked as invisible by their category.
    static constexpr auto invisible = std::to_array<char32_t>({
            0x034f,
            0x115f,
            0x1160,
            0x17b4,
            0x17b5,
            0x3164,
            0xffa0,
    });
    if (isOneOf(blanks, character))
        return Kind::Blank;
    if (isOneOf(forbidden, character))
        return Kind::Forbidden;
    // Variation selectors, and a range set aside for more invisible characters.
    if (isOneOf(invisible, character) || isBetween(character, 0x180b, 0x180f)
        || isBetween(character, 0xfe00, 0xfe0f) || isBetween(character, 0xe0000, 0xe0fff)
        || QChar::isNonCharacter(character))
        return Kind::Invisible;

    switch (QChar::category(character)) {
    case QChar::Separator_Space:
    case QChar::Separator_Line:
    case QChar::Separator_Paragraph:
        return Kind::Blank;
    case QChar::Other_Control:
    case QChar::Other_Format:
    case QChar::Other_Surrogate:
    case QChar::Other_PrivateUse:
        return Kind::Invisible;
    default:
        return Kind::Ordinary;
    }
}

QString onlyVisible(const QString &text)
{
    QString result;
    for (const char32_t character : text.toUcs4()) {
        switch (kindOf(character)) {
        case Kind::Ordinary:
            result += QChar::fromUcs4(character);
            break;
        case Kind::Blank:
            result += u' ';
            break;
        case Kind::Forbidden:
            result += u'_';
            break;
        case Kind::Invisible:
            break;
        }
    }
    return result;
}

// A dot at the start hides a file. Windows drops dots and blanks at the end.
QString withoutEdges(QString text)
{
    static const QRegularExpression edges(u"^[ .]+|[ .]+$"_s);
    return text.remove(edges);
}

// Where the ending begins, with its dot, or the length of the name.
qsizetype endingOf(const QString &name)
{
    const auto isShort = [&](qsizetype dot) {
        return dot > 0 && name.sliced(dot).toUtf8().size() <= maximumEndingBytes;
    };
    const qsizetype dot = name.lastIndexOf(u'.');
    if (!isShort(dot))
        return name.size();
    // As in .tar.gz.
    const qsizetype before = name.lastIndexOf(u'.', dot - 1);
    if (isShort(before)
        && name.sliced(before, dot - before).compare(u".tar", Qt::CaseInsensitive) == 0)
        return before;
    return dot;
}

// The longest beginning that fits and doesn't cut a character that is made of several.
QString beginning(const QString &text, qsizetype bytes)
{
    if (text.toUtf8().size() <= bytes)
        return text;
    QTextBoundaryFinder characters(QTextBoundaryFinder::Grapheme, text);
    qsizetype end = 0;
    for (qsizetype next = 0;
         (next = characters.toNextBoundary()) > 0 && text.first(next).toUtf8().size() <= bytes;)
        end = next;
    return text.first(end);
}

QString shortened(const QString &name)
{
    if (name.toUtf8().size() <= maximumBytes)
        return name;
    const qsizetype dot = endingOf(name);
    const QString ending = name.sliced(dot);
    return withoutEdges(beginning(name.first(dot), maximumBytes - ending.toUtf8().size())) + ending;
}

// On Windows these are devices in every folder, whatever ending they have.
QString withoutDevice(const QString &name)
{
    static const QRegularExpression devices(
            u"^(con|prn|aux|nul|conin\\$|conout\\$|(com|lpt)[0-9\u00b9\u00b2\u00b3]) *(\\.|$)"_s,
            QRegularExpression::CaseInsensitiveOption);
    return devices.match(name).hasMatch() ? u'_' + name : name;
}

} // namespace

QString safeFileName(const QString &name)
{
    // Composed, so that the same name is always the same file.
    QString result = onlyVisible(name).normalized(QString::NormalizationForm_C);
    static const QRegularExpression gaps(u" {2,}"_s);
    result.replace(gaps, u" "_s);
    // Shortening can uncover a device.
    result = withoutDevice(shortened(withoutDevice(withoutEdges(result))));
    // Nothing is left before the ending when one character alone is too long.
    if (result.isEmpty() || result.startsWith(u'.'))
        result.prepend(u"download"_s);
    return result;
}

QString numberedFileName(const QString &name, int number)
{
    if (number == 0)
        return name;
    const qsizetype dot = endingOf(name);
    return u"%1 (%2)%3"_s.arg(name.first(dot), QString::number(number), name.sliced(dot));
}

} // namespace wakaba
