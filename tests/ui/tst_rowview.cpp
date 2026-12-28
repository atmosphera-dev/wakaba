// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "rowview.h"

#include <QAbstractListModel>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSignalSpy>
#include <QTest>

#include <algorithm>
#include <memory>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

// Rows with a name and a height. What the measure says can be wrong on purpose.
struct Row
{
    int name = 0;
    double height = 20;
    double error = 0;
};

class Rows : public QAbstractListModel
{
public:
    enum { NameRole = Qt::UserRole + 1, TallRole, OtherRole };

    int rowCount(const QModelIndex &parent = {}) const override
    {
        return parent.isValid() ? 0 : int(rows.size());
    }
    QVariant data(const QModelIndex &index, int role) const override
    {
        const Row &row = rows.at(index.row());
        return role == NameRole    ? QVariant(row.name)
                : role == TallRole ? QVariant(row.height + row.error)
                                   : QVariant();
    }
    QHash<int, QByteArray> roleNames() const override
    {
        return {{NameRole, "name"}, {TallRole, "tall"}, {OtherRole, "notInTheDelegate"}};
    }

    void insert(int row, const QList<Row> &added)
    {
        beginInsertRows({}, row, row + int(added.size()) - 1);
        for (int i = 0; i < added.size(); ++i)
            rows.insert(row + i, added.at(i));
        endInsertRows();
    }
    void remove(int row, int count)
    {
        beginRemoveRows({}, row, row + count - 1);
        rows.remove(row, count);
        endRemoveRows();
    }
    void setHeight(int row, double height)
    {
        rows[row].height = height;
        emit dataChanged(index(row), index(row), {TallRole});
    }
    void reset(const QList<Row> &all)
    {
        beginResetModel();
        rows = all;
        endResetModel();
    }

    QList<Row> rows;
};

class Measure : public RowMeasure
{
public:
    void reset(const QAbstractItemModel *model) override
    {
        m_rows = static_cast<const Rows *>(model);
        m_count = model ? model->rowCount() : 0;
    }
    void insert(const QAbstractItemModel &, int, int count) override { m_count += count; }
    void remove(int, int count) override { m_count -= count; }
    void update(const QAbstractItemModel &, int, int) override { }
    double height(int row, double width) const override
    {
        // A narrow view needs twice as much.
        ++m_asked;
        return m_rows->rows.at(row).height * (width < 100 ? 2 : 1);
    }

    int count() const { return m_count; }
    int asked() const { return m_asked; }

private:
    const Rows *m_rows = nullptr;
    int m_count = 0;
    mutable int m_asked = 0;
};

QList<Row> rowsFrom(int name, int count, double height = 20)
{
    QList<Row> rows;
    for (int i = 0; i < count; ++i)
        rows.append({name + i, height});
    return rows;
}

} // namespace

class TestRowView : public QObject
{
    Q_OBJECT

private:
    QQmlEngine m_engine;
    std::unique_ptr<QQmlComponent> m_delegate;
    std::unique_ptr<Rows> m_model;
    std::unique_ptr<Measure> m_measure;
    std::unique_ptr<RowView> m_view;

    int name(const QQuickItem *item) const { return item->property("name").toInt(); }
    // The names of all rows with items, from top to bottom, after checking that these lie one
    // under the other as high as they are.
    QList<int> shown() const
    {
        QList<QQuickItem *> items;
        for (QQuickItem *item : m_view->childItems()) {
            if (item->isVisible())
                items.append(item);
        }
        std::ranges::sort(items, {}, [](const QQuickItem *item) { return item->y(); });
        QList<int> names;
        for (qsizetype i = 0; i < items.size(); ++i) {
            const int row = items.at(i)->property("index").toInt();
            names.append(name(items.at(i)));
            if (m_view->itemAt(row) != items.at(i) || m_model->rows.at(row).name != names.last()
                || !items.at(i)->property("inUse").toBool()
                || !qFuzzyCompare(1 + items.at(i)->y(), 1 + m_view->rowTop(row))
                || (i > 0
                    && !qFuzzyCompare(1 + items.at(i)->y(),
                                      1 + items.at(i - 1)->y() + items.at(i - 1)->height())))
                return {-1};
        }
        return names;
    }
    double placeOf(int name) const
    {
        const auto row = std::ranges::find(m_model->rows, name, &Row::name);
        return m_view->rowTop(int(row - m_model->rows.begin())) - m_view->viewY();
    }

private slots:
    void modelRetirementDisposesVisibleAndPooledDelegatesImmediately()
    {
        m_view->settle();
        QVERIFY(!m_view->childItems().isEmpty());
        m_view->setViewY(500);
        m_view->settle();
        const auto children = m_view->childItems();
        QList<QPointer<QQuickItem>> old;
        for (auto *item : children)
            old << item;
        m_view->setModel(nullptr);
        QCOMPARE(m_view->count(), 0);
        const bool noChildren = m_view->childItems().isEmpty();
        const bool noOldData =
                std::ranges::all_of(old, [](const auto &item) { return item.isNull(); });
        m_view->setModel(m_model.get());
        QVERIFY(noChildren);
        QVERIFY(noOldData);
    }

    void initTestCase()
    {
        m_delegate = std::make_unique<QQmlComponent>(&m_engine);
        m_delegate->setData(
                "import QtQuick\nItem { required property int index;"
                " required property int name; required property real tall;"
                " property bool inUse: true; implicitHeight: tall * (width < 100 ? 2 : 1) }",
                {});
        QVERIFY2(m_delegate->isReady(), qPrintable(m_delegate->errorString()));
    }

    void init()
    {
        m_model = std::make_unique<Rows>();
        m_model->rows = rowsFrom(0, 1000);
        m_measure = std::make_unique<Measure>();
        m_view = std::make_unique<RowView>();
        QQmlEngine::setContextForObject(m_view.get(), m_engine.rootContext());
        static_cast<QQmlParserStatus *>(m_view.get())->classBegin();
        m_view->setProperty("spare", 40);
        m_view->setWidth(200);
        m_view->setViewHeight(100);
        m_view->setMeasure(m_measure.get());
        m_view->setDelegate(m_delegate.get());
        m_view->setModel(m_model.get());
        static_cast<QQmlParserStatus *>(m_view.get())->componentComplete();
        m_view->settle();
    }
    void cleanup()
    {
        if (m_view)
            QCOMPARE(m_measure->count(), m_model->rowCount());
        m_view.reset();
    }

    void onlyRowsNearTheVisibleOnes()
    {
        QCOMPARE(shown(), QList<int>({0, 1, 2, 3, 4, 5, 6, 7}));
        QCOMPARE(m_view->end(), 20000);
        m_view->setViewY(10000);
        m_view->settle();
        QCOMPARE(shown(), QList<int>({498, 499, 500, 501, 502, 503, 504, 505, 506, 507}));
        // Up to the end and back in steps: the same few items all the time.
        for (int y = 0; y < 20000; y += 130) {
            m_view->setViewY(y);
            m_view->settle();
            QVERIFY(shown().contains(y / 20));
        }
        QVERIFY(m_view->childItems().size() <= 12);
        QCOMPARE(m_view->corrections(), 0);
    }

    void insertingAbove()
    {
        m_view->setViewY(5005);
        m_view->settle();
        const double before = placeOf(251);
        QSignalSpy places(m_view.get(), &RowView::placesChanged);
        m_model->insert(3, rowsFrom(2000, 7, 33));
        // Right at once, and told before the next picture.
        QCOMPARE(placeOf(251), before);
        QCOMPARE(places.count(), 0);
        m_view->settle();
        QCOMPARE(places.count(), 1);
        QCOMPARE(m_view->start(), -7 * 33);
        QCOMPARE(m_view->end(), 20000);
        QVERIFY(shown().contains(251));
        QCOMPARE(m_view->corrections(), 0);
    }

    // The first row that is completely visible stays, not the one cut off above it.
    void insertingRightBeforeTheVisibleRows()
    {
        m_view->setViewY(5005);
        m_view->settle();
        m_model->insert(251, rowsFrom(2000, 2));
        m_view->settle();
        QCOMPARE(placeOf(251), 15);
        QCOMPARE(placeOf(250), -5 - 40);
    }

    void severalChangesAtOnce()
    {
        m_view->setViewY(5005);
        m_view->settle();
        m_model->remove(10, 200);
        m_model->insert(10, rowsFrom(2000, 150));
        m_model->setHeight(0, 90);
        m_model->insert(0, rowsFrom(3000, 1));
        m_model->remove(300, 5);
        QCOMPARE(placeOf(251), 15);
        m_view->settle();
        QCOMPARE(placeOf(251), 15);
        QVERIFY(shown().contains(251));
    }

    void removingWhatHolds()
    {
        m_view->setViewY(5005);
        m_view->settle();
        const double next = placeOf(253);
        m_model->remove(251, 2);
        m_view->settle();
        QCOMPARE(placeOf(253), next);
        // All that can be seen, and more: what comes next takes the place of the first one.
        QCOMPARE(placeOf(249), 15);
        m_model->remove(245, 50);
        m_view->settle();
        QCOMPARE(placeOf(297), 15);
        // Everything from there on.
        m_model->remove(100, m_model->rowCount() - 100);
        m_view->settle();
        QCOMPARE(m_view->end() - m_view->start(), 2000);
        m_model->remove(0, 100);
        m_view->settle();
        QCOMPARE(m_view->start(), 0);
        QCOMPARE(m_view->end(), 0);
        QCOMPARE(shown(), QList<int>());
        m_model->insert(0, rowsFrom(1, 3));
        m_view->setViewY(0);
        m_view->settle();
        QCOMPARE(shown(), QList<int>({1, 2, 3}));
    }

    void theKeptRowStays()
    {
        m_view->setViewY(5000);
        m_view->setProperty("keptRow", 253);
        m_view->settle();
        // In between what can be seen.
        m_model->insert(252, rowsFrom(2000, 1));
        m_view->settle();
        QCOMPARE(placeOf(253), 60);
        QCOMPARE(placeOf(251), 0);
        // One that can't be seen has no say.
        m_view->setProperty("keptRow", 900);
        m_model->insert(0, rowsFrom(3000, 1));
        m_view->settle();
        QCOMPARE(placeOf(251), 0);
    }

    void theTopStaysTheTop()
    {
        m_view->setViewY(-14);
        m_view->settle();
        m_model->insert(0, rowsFrom(2000, 2));
        m_view->settle();
        QCOMPARE(m_view->start(), 0);
        QCOMPARE(shown().first(), 2000);
    }

    void anotherWidth()
    {
        m_view->setViewY(5005);
        m_view->settle();
        m_view->setWidth(80);
        QCOMPARE(placeOf(251), 15);
        m_view->settle();
        QVERIFY(shown().contains(251));
        QCOMPARE(m_view->end() - m_view->start(), 40000);
        QCOMPARE(m_view->corrections(), 0);
        m_view->setWidth(200);
        m_view->settle();
        QCOMPARE(placeOf(251), 15);
    }

    // A source that isn't shown has no size. Its rows are measured when it gets one.
    void withoutASize()
    {
        m_view->setWidth(0);
        m_view->setViewHeight(0);
        const int before = m_measure->asked();
        m_model->reset(rowsFrom(0, 500));
        m_model->insert(3, rowsFrom(2000, 5));
        m_view->settle();
        QCOMPARE(m_measure->asked(), before);
        QCOMPARE(shown(), QList<int>());
        m_view->setWidth(200);
        m_view->setViewHeight(100);
        m_view->settle();
        QCOMPARE(m_view->end(), 505 * 20);
        QCOMPARE(shown().first(), 0);
        QCOMPARE(m_view->corrections(), 0);
    }

    // It should not happen, but when a row is higher than it was said to be, no other is under it.
    void wrongHeights()
    {
        QList<Row> rows = rowsFrom(0, 100);
        for (const int row : {40, 50, 52, 53})
            rows[row].error = 15;
        m_model->reset(rows);
        m_view->setViewY(1000);
        m_view->settle();
        QVERIFY(!shown().contains(-1));
        QVERIFY(m_view->corrections() >= 3);
        QCOMPARE(placeOf(50), 0);
        QCOMPARE(m_view->rowHeight(52), 35);
    }

    void newModel()
    {
        m_view->setViewY(5005);
        m_view->settle();
        m_model->insert(0, rowsFrom(2000, 2));
        QSignalSpy restarted(m_view.get(), &RowView::restarted);
        connect(m_view.get(), &RowView::restarted, this, [this] { m_view->setViewY(-14); });
        m_model->reset(rowsFrom(50, 4));
        QCOMPARE(restarted.count(), 1);
        QCOMPARE(m_view->start(), 0);
        m_view->settle();
        QCOMPARE(shown(), QList<int>({50, 51, 52, 53}));
        m_view->setModel(nullptr);
        m_view->settle();
        QCOMPARE(m_view->count(), 0);
        QCOMPARE(shown(), QList<int>());
        m_view.reset();
    }

    void currentRow()
    {
        QCOMPARE(m_view->currentRow(), 0);
        m_view->setCurrentRow(10);
        m_model->insert(5, rowsFrom(2000, 3));
        QCOMPARE(m_view->currentRow(), 13);
        m_model->insert(14, rowsFrom(3000, 3));
        QCOMPARE(m_view->currentRow(), 13);
        m_model->remove(0, 4);
        QCOMPARE(m_view->currentRow(), 9);
        m_model->remove(9, 1);
        QCOMPARE(m_view->currentRow(), 9);
        m_model->remove(5, m_model->rowCount() - 5);
        QCOMPARE(m_view->currentRow(), 4);
        m_model->remove(0, 5);
        QCOMPARE(m_view->currentRow(), -1);
        m_model->insert(0, rowsFrom(1, 5));
        QCOMPARE(m_view->currentRow(), 0);
    }

    void values()
    {
        QCOMPARE(m_view->value(7, u"name"_s), QVariant(7));
        QVERIFY(!m_view->value(7, u"nothing"_s).isValid());
        m_model->setHeight(2, 44);
        m_view->settle();
        QCOMPARE(m_view->itemAt(2)->property("tall").toDouble(), 44);
        QCOMPARE(m_view->itemAt(2)->height(), 44);
    }

    // The order on each other is the order of the rows.
    void order()
    {
        for (const double y : {0., 300., 280., 9000., 8950., 9100., 0.}) {
            m_view->setViewY(y);
            m_view->settle();
            QList<int> rows;
            for (const QQuickItem *item : m_view->childItems()) {
                if (item->isVisible())
                    rows.append(item->property("index").toInt());
            }
            QVERIFY(!rows.isEmpty());
            QVERIFY(std::ranges::is_sorted(rows));
        }
    }
};

QTEST_MAIN(TestRowView)
#include "tst_rowview.moc"
