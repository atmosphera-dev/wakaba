// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "tablistmodel.h"

#include <QAbstractItemModelTester>
#include <QSet>
#include <QSignalSpy>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestTabListModel : public QObject
{
    Q_OBJECT

private:
    // A model that is checked for consistency on every change.
    struct CheckedModel : TabListModel
    {
        QAbstractItemModelTester tester{this,
                                        QAbstractItemModelTester::FailureReportingMode::QtTest};

        QVariant value(TabId id, Role role) const { return data(index(rowOf(id)), role); }

        QList<TabId> ids() const
        {
            QList<TabId> result;
            for (int row = 0; row < rowCount(); ++row)
                result.append(data(index(row), IdRole).toLongLong());
            return result;
        }
    };

private slots:
    void startsEmpty()
    {
        CheckedModel model;
        QCOMPARE(model.rowCount(), 0);
        QCOMPARE(model.activeTab(), TabListModel::NoTab);
    }

    void roles()
    {
        CheckedModel model;
        const QHash<int, QByteArray> expected{
                {TabListModel::IdRole, "tabId"},        {TabListModel::TitleRole, "title"},
                {TabListModel::AddressRole, "address"}, {TabListModel::LoadingRole, "loading"},
                {TabListModel::AskingRole, "asking"},   {TabListModel::OpenerRole, "openerId"},
        };
        QCOMPARE(model.roleNames(), expected);
    }

    void appendAddsAtTheEnd()
    {
        CheckedModel model;
        const QUrl address(u"http://wikipedia"_s);
        const TabId a = model.append(address);
        const TabId b = model.append();
        QVERIFY(a != TabListModel::NoTab);
        QCOMPARE(model.ids(), QList<TabId>({a, b}));
        QCOMPARE(model.value(a, TabListModel::AddressRole).toUrl(), address);
        QCOMPARE(model.value(a, TabListModel::TitleRole).toString(), QString());
        QCOMPARE(model.value(a, TabListModel::LoadingRole).toBool(), false);
        QCOMPARE(model.value(a, TabListModel::OpenerRole).toLongLong(), TabListModel::NoTab);
    }

    void onlyTheFirstTabActivatesItself()
    {
        CheckedModel model;
        QSignalSpy activeChanged(&model, &TabListModel::activeTabChanged);
        const TabId a = model.append();
        QCOMPARE(model.activeTab(), a);
        model.append();
        model.openLinked(a, {});
        QCOMPARE(model.activeTab(), a);
        QCOMPARE(activeChanged.count(), 1);
    }

    void linkedTabOpensNextToItsOpener()
    {
        CheckedModel model;
        const TabId a = model.append();
        const TabId b = model.append();
        const TabId child = model.openLinked(a, QUrl(u"http://child"_s));
        QCOMPARE(model.ids(), QList<TabId>({a, child, b}));
        QCOMPARE(model.value(child, TabListModel::OpenerRole).toLongLong(), a);
        QCOMPARE(model.value(child, TabListModel::AddressRole).toUrl(), QUrl(u"http://child"_s));
    }

    void tabsBesideKeepTheirOrder()
    {
        CheckedModel model;
        const TabId a = model.append();
        const TabId b = model.append();
        const TabId first = model.openBeside(a, QUrl(u"http://first"_s));
        const TabId second = model.openLinked(a, {});
        const TabId third = model.openBeside(a, {});
        QCOMPARE(model.ids(), QList<TabId>({a, first, second, third, b}));
        QCOMPARE(model.value(first, TabListModel::OpenerRole).toLongLong(), TabListModel::NoTab);
        QCOMPARE(model.value(first, TabListModel::AddressRole).toUrl(), QUrl(u"http://first"_s));

        // One that opens its own has them behind itself.
        const TabId inner = model.openBeside(first, {});
        QCOMPARE(model.ids(), QList<TabId>({a, first, inner, second, third, b}));
        // One that was moved doesn't count any more.
        QVERIFY(model.move(first, 5));
        const TabId fourth = model.openBeside(a, {});
        QCOMPARE(model.ids(), QList<TabId>({a, fourth, inner, second, third, b, first}));
    }

    void closingALinkedTabGoesBackToItsOpener()
    {
        CheckedModel model;
        const TabId a = model.append();
        const TabId b = model.append();
        const TabId child = model.openLinked(a, {});
        model.move(child, 2);
        model.activate(child);
        QVERIFY(model.close(child));
        QCOMPARE(model.activeTab(), a);

        // Not when the opener is gone, and not when another tab is active.
        const TabId orphan = model.openLinked(a, {});
        model.activate(orphan);
        QVERIFY(model.close(a));
        QVERIFY(model.close(orphan));
        QCOMPARE(model.activeTab(), b);
        const TabId other = model.openLinked(b, {});
        const TabId last = model.append();
        model.activate(last);
        QVERIFY(model.close(other));
        QCOMPARE(model.activeTab(), last);
    }

    void linkedTabNeedsAnOpener()
    {
        CheckedModel model;
        const TabId a = model.append();
        QCOMPARE(model.openLinked(a + 1, {}), TabListModel::NoTab);
        QCOMPARE(model.openLinked(TabListModel::NoTab, {}), TabListModel::NoTab);
        QCOMPARE(model.rowCount(), 1);
    }

    void closingActiveTab_data()
    {
        QTest::addColumn<int>("closed");
        QTest::addColumn<int>("activeAfter");

        QTest::newRow("first") << 0 << 1;
        QTest::newRow("middle") << 1 << 2;
        QTest::newRow("last") << 2 << 1;
    }

    void closingActiveTab()
    {
        QFETCH(int, closed);
        QFETCH(int, activeAfter);
        CheckedModel model;
        const QList<TabId> tabs{model.append(), model.append(), model.append()};
        model.activate(tabs.at(closed));
        QSignalSpy activeChanged(&model, &TabListModel::activeTabChanged);
        QVERIFY(model.close(tabs.at(closed)));
        QCOMPARE(model.activeTab(), tabs.at(activeAfter));
        QCOMPARE(activeChanged.count(), 1);
        QCOMPARE(model.rowCount(), 2);
    }

    void closingInactiveTabKeepsActive()
    {
        CheckedModel model;
        const TabId a = model.append();
        const TabId b = model.append();
        model.activate(b);
        QSignalSpy activeChanged(&model, &TabListModel::activeTabChanged);
        QVERIFY(model.close(a));
        QCOMPARE(model.activeTab(), b);
        QCOMPARE(activeChanged.count(), 0);
    }

    void closingTheOnlyTab()
    {
        CheckedModel model;
        QVERIFY(model.close(model.append()));
        QCOMPARE(model.rowCount(), 0);
        QCOMPARE(model.activeTab(), TabListModel::NoTab);
    }

    void closingOpenerUnlinksItsChildren()
    {
        CheckedModel model;
        const TabId opener = model.append();
        const TabId other = model.append();
        const TabId child1 = model.openLinked(opener, {});
        const TabId child2 = model.openLinked(opener, {});
        const TabId grandchild = model.openLinked(child1, {});

        QSignalSpy dataChanged(&model, &TabListModel::dataChanged);
        QVERIFY(model.close(opener));
        QCOMPARE(model.ids(), QList<TabId>({child1, grandchild, child2, other}));
        QCOMPARE(model.value(child1, TabListModel::OpenerRole).toLongLong(), TabListModel::NoTab);
        QCOMPARE(model.value(child2, TabListModel::OpenerRole).toLongLong(), TabListModel::NoTab);
        QCOMPARE(model.value(grandchild, TabListModel::OpenerRole).toLongLong(), child1);

        QCOMPARE(dataChanged.count(), 2);
        for (const QList<QVariant> &change : dataChanged)
            QCOMPARE(change.at(2).value<QList<int>>(), QList<int>({TabListModel::OpenerRole}));
    }

    void idsAreNeverReused()
    {
        CheckedModel model;
        QSet<TabId> seen;
        for (int round = 0; round < 3; ++round) {
            const TabId first = model.append();
            const TabId second = model.append();
            QVERIFY(!seen.contains(first) && !seen.contains(second));
            seen << first << second;
            model.close(second);
            const TabId third = model.append();
            QVERIFY(!seen.contains(third));
            seen << third;
            model.closeAll();
        }
    }

    void activate()
    {
        CheckedModel model;
        const TabId a = model.append();
        const TabId b = model.append();
        QSignalSpy activeChanged(&model, &TabListModel::activeTabChanged);
        QVERIFY(model.activate(b));
        QCOMPARE(model.activeTab(), b);
        QVERIFY(model.activate(b));
        QCOMPARE(activeChanged.count(), 1);
        QVERIFY(!model.activate(b + 1));
        QVERIFY(!model.activate(TabListModel::NoTab));
        QCOMPARE(model.activeTab(), b);
        QVERIFY(model.activate(a));
    }

    void move_data()
    {
        QTest::addColumn<int>("from");
        QTest::addColumn<int>("to");
        QTest::addColumn<QList<int>>("order");

        QTest::newRow("to the end") << 0 << 3 << QList<int>{1, 2, 3, 0};
        QTest::newRow("to the start") << 3 << 0 << QList<int>{3, 0, 1, 2};
        QTest::newRow("one down") << 1 << 2 << QList<int>{0, 2, 1, 3};
        QTest::newRow("one up") << 2 << 1 << QList<int>{0, 2, 1, 3};
        QTest::newRow("in place") << 2 << 2 << QList<int>{0, 1, 2, 3};
    }

    void move()
    {
        QFETCH(int, from);
        QFETCH(int, to);
        QFETCH(QList<int>, order);
        CheckedModel model;
        const QList<TabId> tabs{model.append(), model.append(), model.append(), model.append()};
        model.activate(tabs.at(from));
        QVERIFY(model.move(tabs.at(from), to));
        QList<TabId> expected;
        for (const int tab : order)
            expected.append(tabs.at(tab));
        QCOMPARE(model.ids(), expected);
        QCOMPARE(model.activeTab(), tabs.at(from));
    }

    void moveOutOfRange()
    {
        CheckedModel model;
        const TabId a = model.append();
        const TabId b = model.append();
        QVERIFY(!model.move(a, 2));
        QVERIFY(!model.move(a, -1));
        QVERIFY(!model.move(b + 1, 0));
        QCOMPARE(model.ids(), QList<TabId>({a, b}));
    }

    void closeAll()
    {
        CheckedModel model;
        QSignalSpy activeChanged(&model, &TabListModel::activeTabChanged);
        model.closeAll();
        QCOMPARE(activeChanged.count(), 0);
        model.append();
        model.append();
        model.closeAll();
        QCOMPARE(model.rowCount(), 0);
        QCOMPARE(model.activeTab(), TabListModel::NoTab);
        QCOMPARE(activeChanged.count(), 2);
    }

    void updates()
    {
        CheckedModel model;
        model.append();
        const TabId tab = model.append();
        const QUrl address(u"http://wikipedia/x"_s);
        QSignalSpy dataChanged(&model, &TabListModel::dataChanged);

        // The second round changes nothing and must not be announced.
        for (int round = 0; round < 2; ++round) {
            QVERIFY(model.setTitle(tab, u"Volcano"_s));
            QVERIFY(model.setAddress(tab, address));
            QVERIFY(model.setLoading(tab, true));
        }
        QCOMPARE(model.value(tab, TabListModel::TitleRole).toString(), u"Volcano"_s);
        QCOMPARE(model.value(tab, TabListModel::AddressRole).toUrl(), address);
        QCOMPARE(model.value(tab, TabListModel::LoadingRole).toBool(), true);

        QCOMPARE(dataChanged.count(), 3);
        const QList<int> roles{TabListModel::TitleRole, TabListModel::AddressRole,
                               TabListModel::LoadingRole};
        for (int i = 0; i < roles.size(); ++i) {
            QCOMPARE(dataChanged.at(i).at(0).toModelIndex().row(), 1);
            QCOMPARE(dataChanged.at(i).at(2).value<QList<int>>(), QList<int>({roles.at(i)}));
        }
    }

    void unknownTabs()
    {
        CheckedModel model;
        const TabId unknown = model.append() + 1;
        QVERIFY(!model.close(unknown));
        QVERIFY(!model.setTitle(unknown, u"x"_s));
        QVERIFY(!model.setAddress(unknown, {}));
        QVERIFY(!model.setLoading(unknown, true));
        QCOMPARE(model.rowOf(unknown), -1);
        QCOMPARE(model.rowCount(), 1);
    }
};

QTEST_GUILESS_MAIN(TestTabListModel)
#include "tst_tablistmodel.moc"
