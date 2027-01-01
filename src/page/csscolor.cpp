// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "csscolor.h"

#include <QList>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

int channel(double fraction)
{
    return int(std::lround(std::clamp(fraction, 0.0, 1.0) * 255));
}

// From linear light to the curve of sRGB.
double srgbCurve(double linear)
{
    return linear <= 0.0031308 ? 12.92 * linear : 1.055 * std::pow(linear, 1 / 2.4) - 0.055;
}

// https://www.w3.org/TR/css-color-4/#color-conversion-code
CssColor fromOklab(double lightness, double a, double b, double alpha)
{
    const double l = std::pow(lightness + 0.3963377774 * a + 0.2158037573 * b, 3);
    const double m = std::pow(lightness - 0.1055613458 * a - 0.0638541728 * b, 3);
    const double s = std::pow(lightness - 0.0894841775 * a - 1.2914855480 * b, 3);
    return {
            .red = channel(srgbCurve(4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s)),
            .green = channel(srgbCurve(-1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s)),
            .blue = channel(srgbCurve(-0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s)),
            .alpha = channel(alpha),
    };
}

QString hexByte(int value)
{
    return u"%1"_s.arg(value, 2, 16, '0'_L1).toUpper();
}

} // namespace

std::optional<CssColor> parseComputedColor(QStringView text)
{
    static const QRegularExpression function(
            u"^(rgba?|oklab|oklch|color)\\((srgb )?([^()]*)\\)$"_s);
    static const QRegularExpression separators(u"[\\s,/]+"_s);
    const QRegularExpressionMatch match = function.matchView(text.trimmed());
    if (!match.hasMatch())
        return std::nullopt;

    const QStringView name = match.capturedView(1);
    // Other color spaces than sRGB keep their name in the third part and fail as a number.
    if ((name == "color"_L1) != match.hasCaptured(2))
        return std::nullopt;

    QList<double> parts;
    for (const QStringView part : match.capturedView(3).split(separators, Qt::SkipEmptyParts)) {
        bool isNumber = part == "none"_L1;
        parts.append(isNumber ? 0 : part.toDouble(&isNumber));
        if (!isNumber)
            return std::nullopt;
    }
    if (parts.size() == 3)
        parts.append(1);
    if (parts.size() != 4)
        return std::nullopt;

    if (name == "oklab"_L1)
        return fromOklab(parts[0], parts[1], parts[2], parts[3]);
    if (name == "oklch"_L1) {
        const double hue = parts[2] * std::numbers::pi / 180;
        return fromOklab(parts[0], parts[1] * std::cos(hue), parts[1] * std::sin(hue), parts[3]);
    }
    const double full = name == "color"_L1 ? 1 : 255;
    return CssColor{channel(parts[0] / full), channel(parts[1] / full), channel(parts[2] / full),
                    channel(parts[3])};
}

QString cssHex(const CssColor &color)
{
    const QString opaque = u'#' + hexByte(color.red) + hexByte(color.green) + hexByte(color.blue);
    return color.alpha == 255 ? opaque : opaque + hexByte(color.alpha);
}

QString qtHex(const CssColor &color)
{
    const QString alpha = color.alpha == 255 ? QString() : hexByte(color.alpha);
    return u'#' + alpha + hexByte(color.red) + hexByte(color.green) + hexByte(color.blue);
}

std::optional<CssColor> parseCssHex(QStringView text)
{
    static const QRegularExpression hex(u"^#(?:[0-9a-fA-F]{3,4}|[0-9a-fA-F]{6}|[0-9a-fA-F]{8})$"_s);
    if (!hex.matchView(text).hasMatch())
        return std::nullopt;
    const QStringView digits = text.sliced(1);
    const bool isShort = digits.size() < 6;
    const auto channel = [&](qsizetype place) {
        // In the short form each digit counts twice.
        const QString two =
                isShort ? QString(2, digits[place]) : digits.sliced(2 * place, 2).toString();
        return two.toInt(nullptr, 16);
    };
    const bool hasAlpha = digits.size() == 4 || digits.size() == 8;
    return CssColor{channel(0), channel(1), channel(2), hasAlpha ? channel(3) : 255};
}

std::optional<CssColor> parseQtHex(QStringView text)
{
    static const QRegularExpression hex(u"^#([0-9a-fA-F]{2})?([0-9a-fA-F]{6})$"_s);
    const QRegularExpressionMatch match = hex.matchView(text);
    if (!match.hasMatch())
        return std::nullopt;
    const int rgb = match.capturedView(2).toInt(nullptr, 16);
    return CssColor{
            .red = rgb >> 16,
            .green = (rgb >> 8) & 0xff,
            .blue = rgb & 0xff,
            .alpha = match.hasCaptured(1) ? match.capturedView(1).toInt(nullptr, 16) : 255,
    };
}

bool isDark(const CssColor &color)
{
    // The relative luminance of https://www.w3.org/TR/WCAG21/#dfn-relative-luminance
    const auto linear = [](int channel) {
        const double part = channel / 255.0;
        return part <= 0.04045 ? part / 12.92 : std::pow((part + 0.055) / 1.055, 2.4);
    };
    const double luminance =
            0.2126 * linear(color.red) + 0.7152 * linear(color.green) + 0.0722 * linear(color.blue);
    // Here black and white stand out equally.
    return luminance < 0.179;
}

} // namespace wakaba
