// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>
#include <QStringView>

#include <optional>

namespace wakaba {

struct CssColor
{
    int red = 0;
    int green = 0;
    int blue = 0;
    int alpha = 255;

    bool operator==(const CssColor &) const = default;
};

// Reads a computed color: rgb(), rgba(), color(srgb), oklab() and oklch(). Colors that
// a normal screen can't show become the nearest channel values.
std::optional<CssColor> parseComputedColor(QStringView text);

// #RRGGBB, or #RRGGBBAA when not opaque: the order CSS uses.
QString cssHex(const CssColor &color);
// Such a text in any of the ways CSS allows, also #RGB and #RGBA.
std::optional<CssColor> parseCssHex(QStringView text);

// Qt puts alpha first: #RRGGBB, or #AARRGGBB when not opaque. A QML color becomes such
// a text, and such a text a QML color.
QString qtHex(const CssColor &color);
std::optional<CssColor> parseQtHex(QStringView text);

// Whether light things stand out on this color better than dark ones.
bool isDark(const CssColor &color);

} // namespace wakaba
