// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>

#include <optional>

namespace wakaba {

// What pagewatcher.js tells about the page. Everything is in CSS pixels.
struct PageReport
{
    // Counts the elements that were pointed at in this page; 0 when there is none.
    int element = 0;
    // Whether any of it can be seen in the view, and the part of it that can. From the
    // visible corner of the page; what only the view cuts off belongs to the part.
    bool seen = true;
    QRectF box;
    QPointF scroll;
    QSizeF viewSize;
    QSizeF pageSize;
    // Device pixels per CSS pixel: page zoom times screen scale.
    double pixelRatio = 1;
    // Whether the element was found by moving the mouse. Otherwise the page moved, or it was
    // pointed at from outside.
    bool byMouse = false;
    // When the mouse moved, or somebody chose from outside, so that this element was found.
    // In milliseconds of the page's clock.
    double pointedAt = 0;
    // The color the page is painted on, as a computed color.
    QString background = {};
};

std::optional<PageReport> parsePageReport(const QString &json);

} // namespace wakaba
