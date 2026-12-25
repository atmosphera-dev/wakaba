// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "domnodes.h"

#include <QJsonArray>

namespace wakaba {

using namespace Qt::StringLiterals;

static void collect(const QJsonObject &node, QList<int> &missing)
{
    const QJsonArray children = node.value("children"_L1).toArray();
    if (children.isEmpty() && node.value("childNodeCount"_L1).toInt() > 0)
        missing.append(node.value("nodeId"_L1).toInt());

    for (const QJsonValue &child : children)
        collect(child.toObject(), missing);
    for (const QLatin1StringView key : {"shadowRoots"_L1, "pseudoElements"_L1}) {
        for (const QJsonValue &child : node.value(key).toArray())
            collect(child.toObject(), missing);
    }
    for (const QLatin1StringView key : {"contentDocument"_L1, "templateContent"_L1}) {
        if (node.contains(key))
            collect(node.value(key).toObject(), missing);
    }
}

QList<int> nodesWithMissingChildren(const QJsonObject &node)
{
    QList<int> missing;
    collect(node, missing);
    return missing;
}

QList<int> nodesWithMissingChildren(const QString &event, const QJsonObject &params)
{
    QList<int> missing;
    if (event == "DOM.childNodeInserted"_L1) {
        collect(params.value("node"_L1).toObject(), missing);
    } else if (event == "DOM.shadowRootPushed"_L1) {
        collect(params.value("root"_L1).toObject(), missing);
    } else if (event == "DOM.setChildNodes"_L1) {
        for (const QJsonValue &node : params.value("nodes"_L1).toArray())
            collect(node.toObject(), missing);
    } else if (event == "DOM.childNodeCountUpdated"_L1) {
        // Comes only for a node whose children were never asked for.
        if (params.value("childNodeCount"_L1).toInt() > 0)
            missing.append(params.value("nodeId"_L1).toInt());
    }
    return missing;
}

} // namespace wakaba
