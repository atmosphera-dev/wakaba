// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QAbstractListModel>
#include <QColor>
#include <QHash>
#include <QList>
#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

// Styles of one element of a fake page, with the roles and methods of the real
// model. Changes are kept for each element until the page changes.
class FakeStyleModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString page READ page WRITE setPage NOTIFY pageChanged)
    Q_PROPERTY(int nodeId READ nodeId WRITE setNodeId NOTIFY nodeIdChanged)
    Q_PROPERTY(QString label READ label NOTIFY labelChanged)

public:
    enum Role {
        PropertyRole = Qt::UserRole + 1,
        ValueRole,
        KindRole,
        NumberRole,
        UnitRole,
        ColorRole,
        PreviousRole,
    };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString page() const { return m_page; }
    void setPage(const QString &page);
    int nodeId() const { return m_nodeId; }
    void setNodeId(int nodeId);
    QString label() const { return m_label; }

    Q_INVOKABLE void choose() { emit chosen(); }
    Q_INVOKABLE void setNumber(int row, double value);
    Q_INVOKABLE void setColor(int row, const QColor &color);
    Q_INVOKABLE void undo(int row);

signals:
    void chosen();
    void pageChanged();
    void nodeIdChanged();
    void labelChanged();
    // What the element's style attribute says now.
    void inlineStyleChanged(int nodeId, const QString &style);

private:
    enum Row {
        FontSize,
        Color,
        RowCount,
    };
    struct Style
    {
        double fontSize = 0;
        QColor color;

        bool operator==(const Style &) const = default;
    };

    Style style() const { return m_changes.value(m_nodeId, m_original); }
    void change(const Style &style, int row);
    void load();

    QString m_page;
    int m_nodeId = 0;
    QString m_label;
    Style m_original;
    QHash<int, Style> m_changes;
};

} // namespace wakaba
