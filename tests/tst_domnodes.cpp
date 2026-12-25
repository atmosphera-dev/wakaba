// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "domnodes.h"

#include <QJsonDocument>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestDomNodes : public QObject
{
    Q_OBJECT

private slots:
    void missingChildren_data()
    {
        QTest::addColumn<QString>("event");
        QTest::addColumn<QByteArray>("params");
        QTest::addColumn<QList<int>>("missing");

        const auto inserted = u"DOM.childNodeInserted"_s;
        QTest::newRow("empty element")
                << inserted << QByteArray(R"({"node":{"nodeId":5,"childNodeCount":0}})")
                << QList<int>{};
        QTest::newRow("text") << inserted << QByteArray(R"({"node":{"nodeId":5,"nodeType":3}})")
                              << QList<int>{};
        QTest::newRow("children not sent")
                << inserted << QByteArray(R"({"node":{"nodeId":5,"childNodeCount":2}})")
                << QList<int>{5};
        QTest::newRow("children sent")
                << inserted
                << QByteArray(R"({"node":{"nodeId":5,"childNodeCount":1,"children":[)"
                              R"({"nodeId":6,"childNodeCount":3}]}})")
                << QList<int>{6};
        QTest::newRow("frame and shadow")
                << inserted
                << QByteArray(R"({"node":{"nodeId":5,"childNodeCount":0,)"
                              R"("contentDocument":{"nodeId":7,"childNodeCount":1},)"
                              R"("shadowRoots":[{"nodeId":8,"childNodeCount":1}]}})")
                << QList<int>{8, 7};
        QTest::newRow("new shadow")
                << u"DOM.shadowRootPushed"_s
                << QByteArray(R"({"hostId":5,"root":{"nodeId":8,"childNodeCount":1}})")
                << QList<int>{8};
        QTest::newRow("next step")
                << u"DOM.setChildNodes"_s
                << QByteArray(R"({"parentId":1,"nodes":[{"nodeId":2,"childNodeCount":1},)"
                              R"({"nodeId":3,"childNodeCount":0}]})")
                << QList<int>{2};
        QTest::newRow("first child")
                << u"DOM.childNodeCountUpdated"_s
                << QByteArray(R"({"nodeId":4,"childNodeCount":1})") << QList<int>{4};
        QTest::newRow("last child gone")
                << u"DOM.childNodeCountUpdated"_s
                << QByteArray(R"({"nodeId":4,"childNodeCount":0})") << QList<int>{};
        QTest::newRow("another event")
                << u"DOM.attributeModified"_s
                << QByteArray(R"({"nodeId":4,"name":"a","value":"b"})") << QList<int>{};
    }

    void missingChildren()
    {
        QFETCH(QString, event);
        QFETCH(QByteArray, params);
        QFETCH(QList<int>, missing);
        QCOMPARE(nodesWithMissingChildren(event, QJsonDocument::fromJson(params).object()),
                 missing);
    }

    void wholeDocument()
    {
        const auto root = QJsonDocument::fromJson(
                R"({"nodeId":1,"childNodeCount":1,"children":[{"nodeId":2,"childNodeCount":2,
                    "children":[{"nodeId":3,"childNodeCount":4},{"nodeId":4,"childNodeCount":0,
                    "templateContent":{"nodeId":5,"childNodeCount":1}}]}]})");
        QCOMPARE(nodesWithMissingChildren(root.object()), QList<int>({3, 5}));
    }
};

QTEST_GUILESS_MAIN(TestDomNodes)
#include "tst_domnodes.moc"
