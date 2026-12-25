// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QJsonArray>
#include <QPoint>
#include <QPointF>
#include <QRectF>

namespace wakaba {

// Three systems meet here:
// - view: device independent pixels from the corner of the page item, as in QML;
// - visible CSS: CSS pixels from the visible corner of the page, scroll taken off;
// - document CSS: CSS pixels from the corner of the document.
// zoom is the page zoom, 1.0 for 100%. The scale of the screen plays no part.

// The point DOM.getNodeForLocation wants (whole document CSS pixels) for a point of the view.
QPoint documentPoint(QPointF view, double zoom, QPointF scroll);

// A box in visible CSS pixels, placed in the view.
QRectF viewRect(const QRectF &visibleCss, double zoom);

// The smallest rectangle around a DevTools quad: x and y of four corners.
// Empty when it isn't a quad.
QRectF boundsOfQuad(const QJsonArray &quad);

} // namespace wakaba
