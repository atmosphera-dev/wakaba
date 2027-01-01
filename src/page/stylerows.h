// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <QStringView>

namespace wakaba {

// One value of an element's style, the way it is shown.
struct StyleValue
{
    enum class Kind { Number, Color, Text };

    QString text = {};
    Kind kind = Kind::Text;
    double number = 0;
    QString unit = {};
    // Only for colors, in Qt's order: #RRGGBB or #AARRGGBB.
    QString color = {};

    bool operator==(const StyleValue &) const = default;
};

// A part of a value that can be changed on its own, for example each number of "10px auto".
struct StylePiece
{
    // Without the unit. While somebody types, what is typed.
    QString text;
    // "px" or "%" for a number, otherwise empty.
    QString unit;

    bool operator==(const StylePiece &) const = default;
};

struct StyleRow
{
    QString property;
    StyleValue value;
};

struct CssColor;

StyleValue numberValue(double number, const QString &unit);
StyleValue colorValue(const CssColor &color);
// For the text of a computed value: a color, one number with its unit, or anything else.
StyleValue readStyleValue(QStringView computed);

// What somebody typed as the value of a property. shown is what was there before: a color
// keeps its look until the page has told what a word like "red" means.
StyleValue typedStyleValue(const QString &text, const StyleValue &shown);
// Whether the page tells this value in the same words. It has others for "2em" and "red".
bool isAsThePageTellsIt(const StyleValue &value);

QList<StylePiece> stylePieces(const StyleValue &value);
// The unit that a piece has now: with "2em" typed in place of "48", "px" is gone.
QString unitOf(const StylePiece &piece);
QString joined(const QList<StylePiece> &pieces);

// A line like "letter-spacing: 3px;" as its property and its value. Each is empty while it
// is missing.
struct StyleLine
{
    QString property;
    QString value;

    bool operator==(const StyleLine &) const = default;
};
StyleLine readStyleLine(const QString &text);

// Whether elements show this property on their own.
bool isShownProperty(const QString &property);
// The smallest number that makes sense for a property.
double smallestNumber(QStringView property);

// The properties whose "auto" matters to styleValueOf.
QStringList possiblyAutomaticProperties();

// The value of a shown property, put together from its sides or corners where it has them.
// computed has the long property names; automatic names those that are "auto".
StyleValue styleValueOf(const QString &property, const QHash<QString, QString> &computed,
                        const QStringList &automatic);

// The rows for an element: font-size and colors always, sizes when they are not zero or
// automatic, and everything in changed.
QList<StyleRow> styleRows(const QHash<QString, QString> &computed, const QStringList &automatic,
                          const QStringList &changed);

} // namespace wakaba
