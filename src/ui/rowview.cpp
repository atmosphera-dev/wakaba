// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "rowview.h"

#include <QQmlContext>
#include <QQmlEngine>
#include <QSet>
#include <QVariantMap>

#include <algorithm>
#include <cmath>
#include <utility>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

// Less than this can't be seen.
constexpr double SameHeight = 0.01;
// Corrected rows can bring others into view, which are corrected too. That comes to an end
// soon, or the delegate can't decide.
constexpr int MostRounds = 5;

} // namespace

RowView::RowView(QQuickItem *parent) : QQuickItem(parent) { }

void RowView::setModel(QAbstractItemModel *model)
{
    if (m_model == model)
        return;
    if (m_model)
        m_model->disconnect(this);
    m_model = model;
    if (model) {
        // What stays in its place is chosen before anyone hears of the change.
        connect(model, &QAbstractItemModel::rowsAboutToBeInserted, this, &RowView::hold);
        connect(model, &QAbstractItemModel::rowsAboutToBeRemoved, this, &RowView::hold);
        connect(model, &QAbstractItemModel::rowsInserted, this,
                [this](const QModelIndex &, int first, int last) {
                    insertRows(first, last - first + 1);
                });
        connect(model, &QAbstractItemModel::rowsRemoved, this,
                [this](const QModelIndex &, int first, int last) {
                    removeRows(first, last - first + 1);
                });
        connect(model, &QAbstractItemModel::dataChanged, this,
                [this](const QModelIndex &first, const QModelIndex &last, const QList<int> &roles) {
                    updateRows(first.row(), last.row() - first.row() + 1, roles);
                });
        connect(model, &QAbstractItemModel::rowsMoved, this, &RowView::restart);
        connect(model, &QAbstractItemModel::layoutChanged, this, &RowView::restart);
        connect(model, &QAbstractItemModel::modelReset, this, &RowView::restart);
        connect(model, &QObject::destroyed, this, &RowView::restart);
    }
    emit modelChanged();
    restart();
}

void RowView::setMeasure(RowMeasure *measure)
{
    if (m_measure == measure)
        return;
    if (m_measure)
        m_measure->disconnect(this);
    m_measure = measure;
    if (measure)
        connect(measure, &RowMeasure::changed, this, &RowView::measureAll);
    emit measureChanged();
    measureAll();
}

void RowView::setDelegate(QQmlComponent *delegate)
{
    if (m_delegate == delegate)
        return;
    clear();
    m_delegate = delegate;
    emit delegateChanged();
    polish();
}

void RowView::setViewY(double y)
{
    if (m_viewY == y)
        return;
    m_viewY = y;
    emit viewChanged();
    polish();
}

void RowView::setViewHeight(double height)
{
    if (m_viewHeight == height)
        return;
    m_viewHeight = height;
    emit viewChanged();
    polish();
}

void RowView::setCurrentRow(int row)
{
    if (m_currentRow == row)
        return;
    m_currentRow = row;
    emit currentRowChanged();
}

void RowView::componentComplete()
{
    QQuickItem::componentComplete();
    restart();
}

void RowView::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.width() == m_width)
        return;
    hold();
    m_width = newGeometry.width();
    for (int row = 0; row < count(); ++row)
        m_heights.set(row, measured(row));
    moveStart();
}

void RowView::updatePolish()
{
    settle();
}

bool RowView::canShow() const
{
    return m_model && m_measure && m_delegate && m_width > 0 && m_viewHeight > 0 && count() > 0;
}

// Everything from the beginning.
void RowView::restart()
{
    if (!isComponentComplete())
        return;
    // Reuse is only within one model's rows. A replacement/reset must not
    // retain the old model's text in hidden, still-accessible delegates.
    clear();
    m_roles.clear();
    if (m_model) {
        const QHash<int, QByteArray> names = m_model->roleNames();
        for (auto name = names.cbegin(); name != names.cend(); ++name)
            m_roles.insert(name.key(), name.value());
    }
    m_heights.reset({});
    m_start = 0;
    m_changed = false;
    m_hold.reset();
    measureAll();
    setCurrentRow(count() > 0 ? 0 : -1);
    // The new places first, because the start depends on them.
    emit placesChanged();
    emit restarted();
}

void RowView::measureAll()
{
    if (!isComponentComplete() || !m_measure)
        return;
    if (count() > 0)
        hold();
    m_measure->reset(m_model);
    QList<double> heights(m_model ? m_model->rowCount() : 0);
    for (int row = 0; row < heights.size(); ++row)
        heights[row] = measured(row);
    m_heights.reset(heights);
    moveStart();
    polish();
}

// Without a width, as in a source that is not shown yet, there is nothing to measure.
double RowView::measured(int row) const
{
    return m_width > 0 ? m_measure->height(row, m_width) : 0;
}

// The row whose place is not to change now, or none at the very top.
std::optional<RowView::Hold> RowView::rowToHold() const
{
    const double bottom = m_viewY + m_viewHeight;
    if (count() == 0 || m_viewHeight <= 0)
        return {};
    if (m_keptRow >= 0 && m_keptRow < count()) {
        const double top = rowTop(m_keptRow);
        if (top + rowHeight(m_keptRow) > m_viewY && top < bottom)
            return Hold{m_keptRow, top};
    }
    if (m_viewY <= m_start)
        return {};
    int row = rowAt(m_viewY);
    if (rowTop(row) < m_viewY && row + 1 < count() && rowTop(row + 1) < bottom)
        ++row;
    return Hold{row, rowTop(row)};
}

// Comes before each change of the rows. Several changes before the next picture are one.
void RowView::hold()
{
    if (!m_changed)
        m_hold = rowToHold();
    m_changed = true;
    polish();
}

void RowView::insertRows(int row, int count)
{
    if (!isComponentComplete() || !m_measure)
        return;
    hold();
    m_measure->insert(*m_model, row, count);
    QList<double> heights(count);
    for (int i = 0; i < count; ++i)
        heights[i] = measured(row + i);
    m_heights.insert(row, heights);
    moveItems(row, count);
    if (m_hold && m_hold->row >= row)
        m_hold->row += count;
    moveStart();
    if (m_currentRow < 0)
        setCurrentRow(0);
    else if (m_currentRow >= row && this->count() > count)
        setCurrentRow(m_currentRow + count);
}

void RowView::removeRows(int row, int count)
{
    if (!isComponentComplete() || !m_measure)
        return;
    hold();
    if (m_hold && m_hold->row >= row) {
        if (m_hold->row >= row + count) {
            m_hold->row -= count;
        } else {
            // The next one that is left holds its place if it can be seen, or else takes this.
            const double next = rowTop(row + count);
            m_hold->row = row;
            if (next < m_viewY + m_viewHeight)
                m_hold->y = next;
        }
    }
    m_measure->remove(row, count);
    m_heights.remove(row, count);
    for (int gone = row; gone < row + count; ++gone) {
        if (QQuickItem *item = m_items.take(gone))
            putAway(item);
    }
    moveItems(row + count, -count);
    moveStart();
    if (m_currentRow >= row + count)
        setCurrentRow(m_currentRow - count);
    else if (m_currentRow >= row)
        setCurrentRow(std::min(row, this->count() - 1));
}

void RowView::updateRows(int row, int count, const QList<int> &roles)
{
    if (!isComponentComplete() || !m_measure)
        return;
    m_measure->update(*m_model, row, count);
    for (int i = row; i < row + count; ++i) {
        const double height = measured(i);
        if (std::abs(height - m_heights.height(i)) > SameHeight) {
            hold();
            m_heights.set(i, height);
        }
        if (QQuickItem *item = m_items.value(i))
            fill(item, i, roles);
    }
    moveStart();
}

// The rows from this one on have new numbers.
void RowView::moveItems(int from, int by)
{
    QHash<int, QQuickItem *> moved;
    for (auto item = m_items.cbegin(); item != m_items.cend(); ++item) {
        const bool moves = item.key() >= from;
        moved.insert(moves ? item.key() + by : item.key(), item.value());
        if (moves)
            item.value()->setProperty("index", item.key() + by);
    }
    m_items = moved;
}

QVariant RowView::value(int row, const QString &role) const
{
    return m_model ? m_model->index(row, 0).data(m_roles.key(role.toUtf8(), -1)) : QVariant();
}

void RowView::settle()
{
    if (m_settling || !isComponentComplete())
        return;
    m_settling = true;
    for (int round = 0; round < MostRounds; ++round) {
        m_hold.reset();
        // Whoever scrolls this may answer with another viewY.
        if (std::exchange(m_changed, false))
            emit placesChanged();
        if (showRows())
            break;
    }
    m_settling = false;
}

// Makes sure that there are items for the rows near the visible ones, and only for these.
// Returns false when one of them had another height than expected.
bool RowView::showRows()
{
    const bool shows = canShow();
    const int first = shows ? rowAt(m_viewY - m_spare) : 0;
    const int last = shows ? rowAt(m_viewY + m_viewHeight + m_spare) : -1;
    for (auto item = m_items.begin(); item != m_items.end();) {
        if (item.key() < first || item.key() > last) {
            putAway(*item);
            item = m_items.erase(item);
        } else {
            ++item;
        }
    }

    QList<int> added;
    for (int row = first; row <= last; ++row) {
        QQuickItem *item = m_items.value(row);
        if (!item) {
            item = makeItem(row);
            if (!item)
                return true;
            m_items.insert(row, item);
            added.append(row);
        }
        item->setWidth(m_width);
        item->setY(rowTop(row));
    }
    arrange(added);

    bool right = true;
    for (auto item = m_items.cbegin(); item != m_items.cend(); ++item)
        right = !correct(item.key(), *item.value()) && right;
    return right;
}

// Screen readers read the items in the order they lie on each other.
void RowView::arrange(const QList<int> &added)
{
    const QSet<int> fresh(added.cbegin(), added.cend());
    QList<int> waiting;
    int arranged = -1;
    for (const int row : added) {
        QQuickItem *before = m_items.value(row - 1);
        if (before && (!fresh.contains(row - 1) || arranged == row - 1)) {
            m_items.value(row)->stackAfter(before);
            arranged = row;
        } else {
            waiting.append(row);
        }
    }
    for (auto row = waiting.crbegin(); row != waiting.crend(); ++row) {
        if (QQuickItem *after = m_items.value(*row + 1))
            m_items.value(*row)->stackBefore(after);
    }
}

// An item that shows this row: one that was put away, or a new one.
QQuickItem *RowView::makeItem(int row)
{
    if (!m_spareItems.isEmpty()) {
        QQuickItem *item = m_spareItems.takeLast();
        item->setWidth(m_width);
        fill(item, row);
        item->setProperty("inUse", true);
        item->setVisible(true);
        return item;
    }
    QQmlContext *context = m_delegate->creationContext();
    QObject *object = m_delegate->beginCreate(context ? context : qmlContext(this));
    auto *item = qobject_cast<QQuickItem *>(object);
    if (!item) {
        qWarning("RowView: the delegate can't be made: %s", qPrintable(m_delegate->errorString()));
        delete object;
        return nullptr;
    }
    item->setParent(this);
    item->setParentItem(this);
    QVariantMap values = valuesOf(*item, row);
    values.insert(u"width"_s, m_width);
    m_delegate->setInitialProperties(item, values);
    m_delegate->completeCreate();
    return item;
}

// What an item needs to know to show a row. Without roles it is everything.
QVariantMap RowView::valuesOf(const QQuickItem &item, int row, const QList<int> &roles) const
{
    QVariantMap values;
    if (roles.isEmpty())
        values.insert(u"index"_s, row);
    const QModelIndex index = m_model->index(row, 0);
    for (auto role = m_roles.cbegin(); role != m_roles.cend(); ++role) {
        if ((roles.isEmpty() || roles.contains(role.key()))
            && item.metaObject()->indexOfProperty(role.value().constData()) >= 0)
            values.insert(QString::fromUtf8(role.value()), index.data(role.key()));
    }
    return values;
}

void RowView::fill(QQuickItem *item, int row, const QList<int> &roles)
{
    const QVariantMap values = valuesOf(*item, row, roles);
    for (auto value = values.cbegin(); value != values.cend(); ++value)
        item->setProperty(value.key().toUtf8().constData(), value.value());
}

void RowView::putAway(QQuickItem *item)
{
    item->setProperty("inUse", false);
    item->setVisible(false);
    m_spareItems.append(item);
}

// Takes over the height a row really has. Returns whether that was needed.
bool RowView::correct(int row, const QQuickItem &item)
{
    const double height = item.implicitHeight();
    if (std::abs(height - m_heights.height(row)) <= SameHeight)
        return false;
    hold();
    m_heights.set(row, height);
    moveStart();
    ++m_corrections;
    return true;
}

// After a change of the rows, puts the held one back in its place.
void RowView::moveStart()
{
    if (count() == 0) {
        m_start = 0;
        m_hold.reset();
    } else if (m_hold) {
        m_start = m_hold->y - m_heights.top(m_hold->row);
    }
}

void RowView::clear()
{
    const auto items = std::exchange(m_items, {});
    const auto spare = std::exchange(m_spareItems, {});
    qDeleteAll(items);
    qDeleteAll(spare);
}

} // namespace wakaba
