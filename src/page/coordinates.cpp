// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "coordinates.h"

#include <algorithm>
#include <cmath>

namespace wakaba {

QPoint documentPoint(QPointF view, double zoom, QPointF scroll)
{
    const QPointF point = view / zoom + scroll;
    // Down, not to the nearest: a pixel covers everything from its corner to the next one.
    return {int(std::floor(point.x())), int(std::floor(point.y()))};
}

QRectF viewRect(const QRectF &visibleCss, double zoom)
{
    return {visibleCss.topLeft() * zoom, visibleCss.size() * zoom};
}

QRectF boundsOfQuad(const QJsonArray &quad)
{
    if (quad.size() != 8)
        return {};
    const auto [left, right] = std::minmax(
            {quad[0].toDouble(), quad[2].toDouble(), quad[4].toDouble(), quad[6].toDouble()});
    const auto [top, bottom] = std::minmax(
            {quad[1].toDouble(), quad[3].toDouble(), quad[5].toDouble(), quad[7].toDouble()});
    return {QPointF(left, top), QPointF(right, bottom)};
}

} // namespace wakaba
