// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "stylerows.h"

#include "csscolor.h"

#include <QRegularExpression>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

struct ShownProperty
{
    QString name;
    bool always;
    // In the order of the shorthand; empty for a property without parts.
    QStringList parts;
};

const QList<ShownProperty> &shownProperties()
{
    static const QList<ShownProperty> properties{
            {u"font-size"_s, true, {}},
            {u"color"_s, true, {}},
            {u"background-color"_s, true, {}},
            {u"padding"_s,
             false,
             {u"padding-top"_s, u"padding-right"_s, u"padding-bottom"_s, u"padding-left"_s}},
            {u"margin"_s,
             false,
             {u"margin-top"_s, u"margin-right"_s, u"margin-bottom"_s, u"margin-left"_s}},
            {u"border-radius"_s,
             false,
             {u"border-top-left-radius"_s, u"border-top-right-radius"_s,
              u"border-bottom-right-radius"_s, u"border-bottom-left-radius"_s}},
            {u"width"_s, false, {}},
    };
    return properties;
}

StyleValue longValueOf(const QString &property, const QHash<QString, QString> &computed,
                       const QStringList &automatic)
{
    return readStyleValue(automatic.contains(property) ? u"auto"_s : computed.value(property));
}

// The shortest way to write four sides or corners, by the rules of CSS shorthands.
QString shorthand(const std::array<QString, 4> &parts)
{
    const auto &[first, second, third, fourth] = parts;
    QStringList written{first, second, third, fourth};
    if (second == fourth) {
        written.removeLast();
        if (first == third) {
            written.removeLast();
            if (first == second)
                written.removeLast();
        }
    }
    return written.join(u' ');
}

bool isZeroOrAutomatic(const StyleValue &value)
{
    if (value.kind == StyleValue::Kind::Number)
        return value.number == 0;
    const auto parts = QStringView(value.text).split(u' ', Qt::SkipEmptyParts);
    return std::ranges::all_of(parts, [](QStringView part) {
        return part == "auto"_L1 || part == "0px"_L1 || part == "0%"_L1;
    });
}

} // namespace

StyleValue numberValue(double number, const QString &unit)
{
    // Two digits are more than anyone can see; adding 0 turns -0 into 0.
    const double rounded = std::round(number * 100) / 100 + 0.0;
    return {
            .text = QString::number(rounded, 'g', 12) + unit,
            .kind = StyleValue::Kind::Number,
            .number = rounded,
            .unit = unit,
    };
}

StyleValue colorValue(const CssColor &color)
{
    // The word says what #00000000 only hides.
    const QString text = color.alpha == 0 ? u"transparent"_s : cssHex(color);
    return {.text = text, .kind = StyleValue::Kind::Color, .color = qtHex(color)};
}

StyleValue readStyleValue(QStringView computed)
{
    if (const auto color = parseComputedColor(computed))
        return colorValue(*color);
    static const QRegularExpression numberWithUnit(u"^([+-]?[0-9.]+(?:e[+-]?[0-9]+)?)(px|%)$"_s);
    const QRegularExpressionMatch match = numberWithUnit.matchView(computed);
    bool isNumber = false;
    const double number = match.capturedView(1).toDouble(&isNumber);
    if (isNumber)
        return numberValue(number, match.captured(2));
    return {.text = computed.toString()};
}

double smallestNumber(QStringView property)
{
    return property == "margin"_L1 ? std::numeric_limits<double>::lowest() : 0;
}

QStringList possiblyAutomaticProperties()
{
    return {u"width"_s, u"margin-top"_s, u"margin-right"_s, u"margin-bottom"_s, u"margin-left"_s};
}

static QString radiusShorthand(const std::array<QString, 4> &parts)
{
    std::array<QString, 4> horizontal;
    std::array<QString, 4> vertical;
    for (size_t corner = 0; corner < parts.size(); ++corner) {
        const QString &part = parts[corner];
        qsizetype split = 0;
        int depth = 0;
        for (; split < part.size(); ++split) {
            if (part[split] == u'(')
                ++depth;
            else if (part[split] == u')')
                --depth;
            else if (depth == 0 && part[split].isSpace())
                break;
        }
        horizontal[corner] = part.first(split);
        vertical[corner] = split < part.size() ? part.sliced(split).trimmed() : part;
    }
    const QString across = shorthand(horizontal);
    return horizontal == vertical ? across : across + u" / "_s + shorthand(vertical);
}

StyleValue styleValueOf(const QString &property, const QHash<QString, QString> &computed,
                        const QStringList &automatic)
{
    const auto &shown = shownProperties();
    const auto it = std::ranges::find(shown, property, &ShownProperty::name);
    if (it == shown.cend() || it->parts.isEmpty())
        return longValueOf(property, computed, automatic);

    std::array<QString, 4> parts;
    std::ranges::transform(it->parts, parts.begin(), [&](const QString &part) {
        return longValueOf(part, computed, automatic).text;
    });
    return readStyleValue(property == u"border-radius" ? radiusShorthand(parts) : shorthand(parts));
}

QList<StyleRow> styleRows(const QHash<QString, QString> &computed, const QStringList &automatic,
                          const QStringList &changed)
{
    QList<StyleRow> rows;
    for (const ShownProperty &property : shownProperties()) {
        const StyleValue value = styleValueOf(property.name, computed, automatic);
        if (property.always || changed.contains(property.name) || !isZeroOrAutomatic(value))
            rows.append({property.name, value});
    }
    return rows;
}

} // namespace wakaba
