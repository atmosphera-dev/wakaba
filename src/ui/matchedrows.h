// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QAbstractItemModel>
#include <QObject>
#include <QPointer>
#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

// Which rows of a source model belong to one node, kept current while the model
// changes. The model has firstRow(nodeId), lastRow(nodeId) and an indent role.
class MatchedRows : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QAbstractItemModel *model READ model WRITE setModel NOTIFY modelChanged)
    // 0 means no node.
    Q_PROPERTY(int nodeId READ nodeId WRITE setNodeId NOTIFY nodeIdChanged)
    // Both -1 when the node has no rows.
    Q_PROPERTY(int first READ first NOTIFY rowsChanged)
    Q_PROPERTY(int last READ last NOTIFY rowsChanged)
    // The indent of the first row.
    Q_PROPERTY(int indent READ indent NOTIFY rowsChanged)

public:
    using QObject::QObject;

    QAbstractItemModel *model() const { return m_model; }
    void setModel(QAbstractItemModel *model);
    int nodeId() const { return m_nodeId; }
    void setNodeId(int nodeId);
    int first() const { return m_rows.first; }
    int last() const { return m_rows.last; }
    int indent() const { return m_rows.indent; }

    Q_INVOKABLE bool contains(int row) const;

signals:
    void modelChanged();
    void nodeIdChanged();
    void rowsChanged();

private:
    struct Rows
    {
        int first = -1;
        int last = -1;
        int indent = 0;

        bool operator==(const Rows &) const = default;
    };

    Rows findRows() const;
    void refresh();

    QPointer<QAbstractItemModel> m_model;
    int m_nodeId = 0;
    Rows m_rows;
};

} // namespace wakaba
