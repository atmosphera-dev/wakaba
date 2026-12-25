// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>

namespace wakaba {

// The nodes in or below a DevTools node whose children exist but were not sent.
QList<int> nodesWithMissingChildren(const QJsonObject &node);

// The same for the nodes a DOM event brings.
QList<int> nodesWithMissingChildren(const QString &event, const QJsonObject &params);

} // namespace wakaba
