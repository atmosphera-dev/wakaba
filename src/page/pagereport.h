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
    // From the visible corner of the page.
    QRectF box;
    QPointF scroll;
    QSizeF viewSize;
    QSizeF pageSize;
    // Device pixels per CSS pixel: page zoom times screen scale.
    double pixelRatio = 1;
};

std::optional<PageReport> parsePageReport(const QString &json);

} // namespace wakaba
