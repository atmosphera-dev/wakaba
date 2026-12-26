// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pagereport.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace wakaba {

using namespace Qt::StringLiterals;

std::optional<PageReport> parsePageReport(const QString &json)
{
    const QJsonObject report = QJsonDocument::fromJson(json.toUtf8()).object();
    const QJsonArray box = report.value("box"_L1).toArray();
    const QJsonArray scroll = report.value("scroll"_L1).toArray();
    const QJsonArray view = report.value("view"_L1).toArray();
    const QJsonArray page = report.value("page"_L1).toArray();
    const double pixelRatio = report.value("pixelRatio"_L1).toDouble();
    if (box.size() != 4 || scroll.size() != 2 || view.size() != 2 || page.size() != 2
        || pixelRatio <= 0) {
        return std::nullopt;
    }

    return PageReport{
            .element = report.value("element"_L1).toInt(),
            .seen = report.value("seen"_L1).toBool(true),
            .box = {box[0].toDouble(), box[1].toDouble(), box[2].toDouble(), box[3].toDouble()},
            .scroll = {scroll[0].toDouble(), scroll[1].toDouble()},
            .viewSize = {view[0].toDouble(), view[1].toDouble()},
            .pageSize = {page[0].toDouble(), page[1].toDouble()},
            .pixelRatio = pixelRatio,
            .byMouse = report.value("byMouse"_L1).toBool(),
            .pointedAt = report.value("pointedAt"_L1).toDouble(),
            .background = report.value("background"_L1).toString(),
    };
}

} // namespace wakaba
