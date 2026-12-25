// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "matchedrows.h"

#include <QMetaObject>

namespace wakaba {

namespace {

int rowFrom(QAbstractItemModel *model, const char *method, int nodeId)
{
    int row = -1;
    QMetaObject::invokeMethod(model, method, Qt::DirectConnection, qReturnArg(row), nodeId);
    return row;
}

} // namespace

void MatchedRows::setModel(QAbstractItemModel *model)
{
    if (m_model == model)
        return;
    if (m_model)
        m_model->disconnect(this);
    m_model = model;
    if (model) {
        connect(model, &QAbstractItemModel::rowsInserted, this, &MatchedRows::refresh);
        connect(model, &QAbstractItemModel::rowsRemoved, this, &MatchedRows::refresh);
        connect(model, &QAbstractItemModel::rowsMoved, this, &MatchedRows::refresh);
        connect(model, &QAbstractItemModel::layoutChanged, this, &MatchedRows::refresh);
        connect(model, &QAbstractItemModel::dataChanged, this, &MatchedRows::refresh);
        connect(model, &QAbstractItemModel::modelReset, this, &MatchedRows::refresh);
        connect(model, &QObject::destroyed, this, &MatchedRows::refresh);
    }
    emit modelChanged();
    refresh();
}

void MatchedRows::setNodeId(int nodeId)
{
    if (m_nodeId == nodeId)
        return;
    m_nodeId = nodeId;
    emit nodeIdChanged();
    refresh();
}

bool MatchedRows::contains(int row) const
{
    return m_rows.first >= 0 && row >= m_rows.first && row <= m_rows.last;
}

MatchedRows::Rows MatchedRows::findRows() const
{
    if (!m_model || m_nodeId == 0)
        return {};
    Rows rows;
    rows.first = rowFrom(m_model, "firstRow", m_nodeId);
    rows.last = rowFrom(m_model, "lastRow", m_nodeId);
    if (rows.first < 0 || rows.last < rows.first || rows.last >= m_model->rowCount())
        return {};
    const int role = m_model->roleNames().key("indent", -1);
    rows.indent = m_model->index(rows.first, 0).data(role).toInt();
    return rows;
}

void MatchedRows::refresh()
{
    const Rows rows = findRows();
    if (m_rows == rows)
        return;
    m_rows = rows;
    emit rowsChanged();
}

} // namespace wakaba
