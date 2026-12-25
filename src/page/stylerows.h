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
