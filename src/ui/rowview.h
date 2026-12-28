// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "rowheights.h"
#include "rowmeasure.h"

#include <QAbstractItemModel>
#include <QByteArray>
#include <QHash>
#include <QList>
#include <QPointer>
#include <QQmlComponent>
#include <QQuickItem>
#include <QVariantMap>

#include <optional>

namespace wakaba {

// Rows of different heights in a Flickable. It knows the place of every row from the start, so
// nothing has to be guessed, and it only has items for the rows near the visible ones. This is
// what a ListView can't do: it guesses the heights of rows it hasn't shown yet.
//
// The way to do it, exact heights, items for a window of rows, and a place that holds while
// something above changes, comes from anthracite's prototype. No code was taken from there.
//
// While rows come, go or change their heights, what is looked at stays where it is: the row
// that is kept, or else the first one that is completely visible. The others move, so the
// first row is not always at 0 but at start. At the very top the first row stays there.
//
// The delegate is a component with the properties index, inUse and one for each of the model's
// roles it needs, and an implicitHeight, which is checked against the measured one.
class RowView : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QAbstractItemModel *model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(wakaba::RowMeasure *measure READ measure WRITE setMeasure NOTIFY measureChanged)
    Q_PROPERTY(QQmlComponent *delegate READ delegate WRITE setDelegate NOTIFY delegateChanged)
    Q_PROPERTY(int count READ count NOTIFY placesChanged)

    // The visible part of this item.
    Q_PROPERTY(double viewY READ viewY WRITE setViewY NOTIFY viewChanged)
    Q_PROPERTY(double viewHeight READ viewHeight WRITE setViewHeight NOTIFY viewChanged)
    // How far above and below the visible part there are items.
    Q_PROPERTY(double spare MEMBER m_spare NOTIFY viewChanged)

    // Where the first row starts and the last one ends.
    Q_PROPERTY(double start READ start NOTIFY placesChanged)
    Q_PROPERTY(double end READ end NOTIFY placesChanged)

    // The row that stays in its place while it is visible, or -1.
    Q_PROPERTY(int keptRow MEMBER m_keptRow NOTIFY keptRowChanged)
    // The row the keyboard is on, or -1. It goes with its row when others come or go.
    Q_PROPERTY(int currentRow READ currentRow WRITE setCurrentRow NOTIFY currentRowChanged)

    // How often a row turned out to be higher or lower than measured. It should never happen.
    Q_PROPERTY(int corrections READ corrections NOTIFY placesChanged)

public:
    explicit RowView(QQuickItem *parent = nullptr);

    QAbstractItemModel *model() const { return m_model; }
    void setModel(QAbstractItemModel *model);
    RowMeasure *measure() const { return m_measure; }
    void setMeasure(RowMeasure *measure);
    QQmlComponent *delegate() const { return m_delegate; }
    void setDelegate(QQmlComponent *delegate);
    int count() const { return m_heights.count(); }
    double viewY() const { return m_viewY; }
    void setViewY(double y);
    double viewHeight() const { return m_viewHeight; }
    void setViewHeight(double height);
    double start() const { return m_start; }
    double end() const { return m_start + m_heights.total(); }
    int currentRow() const { return m_currentRow; }
    void setCurrentRow(int row);
    int corrections() const { return m_corrections; }

    // The upper edge of a row. The row after the last starts where that one ends.
    Q_INVOKABLE double rowTop(int row) const { return m_start + m_heights.top(row); }
    Q_INVOKABLE double rowHeight(int row) const { return m_heights.height(row); }
    // The row at this place, or the closest one.
    Q_INVOKABLE int rowAt(double y) const { return m_heights.rowAt(y - m_start); }
    // The item of a row, if there is one.
    Q_INVOKABLE QQuickItem *itemAt(int row) const { return m_items.value(row); }
    // What the model has in a role of this row.
    Q_INVOKABLE QVariant value(int row, const QString &role) const;
    // Does now what otherwise waits for the next picture. All places are right then.
    Q_INVOKABLE void settle();

signals:
    void modelChanged();
    void measureChanged();
    void delegateChanged();
    void viewChanged();
    void placesChanged();
    void keptRowChanged();
    void currentRowChanged();
    // All rows are new; whoever shows them should start at the top.
    void restarted();

protected:
    void componentComplete() override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void updatePolish() override;

private:
    // A row, and where it stays.
    struct Hold
    {
        int row = 0;
        double y = 0;
    };

    bool canShow() const;
    void restart();
    void measureAll();
    double measured(int row) const;
    std::optional<Hold> rowToHold() const;
    void hold();
    void insertRows(int row, int count);
    void removeRows(int row, int count);
    void updateRows(int row, int count, const QList<int> &roles);
    void moveItems(int from, int by);
    bool showRows();
    void arrange(const QList<int> &added);
    QQuickItem *makeItem(int row);
    QVariantMap valuesOf(const QQuickItem &item, int row, const QList<int> &roles = {}) const;
    void fill(QQuickItem *item, int row, const QList<int> &roles = {});
    void putAway(QQuickItem *item);
    bool correct(int row, const QQuickItem &item);
    void moveStart();
    void clear();

    QPointer<QAbstractItemModel> m_model;
    QPointer<RowMeasure> m_measure;
    QPointer<QQmlComponent> m_delegate;
    RowHeights m_heights;
    double m_width = 0;
    double m_viewY = 0;
    double m_viewHeight = 0;
    double m_spare = 320;
    double m_start = 0;
    int m_keptRow = -1;
    int m_currentRow = -1;
    int m_corrections = 0;
    // What holds its place since the rows changed. Without a row it is the start.
    bool m_changed = false;
    std::optional<Hold> m_hold;
    bool m_settling = false;

    // The model's roles by number, with the names of the delegate's properties.
    QHash<int, QByteArray> m_roles;
    QHash<int, QQuickItem *> m_items;
    QList<QQuickItem *> m_spareItems;
};

} // namespace wakaba
