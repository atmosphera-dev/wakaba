// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "scriptedpage.h"
#include "pageinspector.h"

#include <QJsonArray>
#include <QSignalSpy>
#include <QTest>

#include <chrono>
#include <memory>

using namespace wakaba;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

class TestPageInspector : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<ScriptedPage> m_page;
    std::unique_ptr<PageInspector> m_inspector;

    // What the private script says. Element n has node id 100 + n.
    void report(int element, const QRectF &box = {40, 40, 600, 120}, QPointF scroll = {},
                double pixelRatio = 1, double pointedAt = 0, bool byMouse = false)
    {
        const QJsonObject payload{
                {u"element"_s, element},
                {u"box"_s, QJsonArray{box.x(), box.y(), box.width(), box.height()}},
                {u"scroll"_s, QJsonArray{scroll.x(), scroll.y()}},
                {u"view"_s, QJsonArray{800, 600}},
                {u"page"_s, QJsonArray{800, 3000}},
                {u"pixelRatio"_s, pixelRatio},
                {u"pointedAt"_s, pointedAt},
                {u"byMouse"_s, byMouse},
        };
        binding(u"wakabaReport"_s,
                QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact)));
    }
    // Since then the page's clock runs.
    void startClock(std::chrono::duration<double> ago)
    {
        const std::chrono::duration<double> now =
                std::chrono::steady_clock::now().time_since_epoch();
        m_page->scripts[u"Performance.getMetrics"_s] = [start = (now - ago).count()](
                                                               const QJsonObject &) {
            const QJsonObject other{{u"name"_s, u"Timestamp"_s}, {u"value"_s, 1}};
            const QJsonObject metric{{u"name"_s, u"NavigationStart"_s}, {u"value"_s, start}};
            return ScriptedPage::Answer{{{u"metrics"_s, QJsonArray{other, metric}}}};
        };
    }
    // When the page was told that something was chosen. Null when it takes its own time.
    QJsonValue toldTime() const
    {
        const auto calls = m_page->sentParams(u"Runtime.callFunctionOn"_s);
        return calls.isEmpty() ? QJsonValue(QJsonValue::Undefined)
                               : calls.last()["arguments"_L1][0]["value"_L1];
    }
    void binding(const QString &name, const QString &payload, int world = 9)
    {
        m_page->event(
                u"Runtime.bindingCalled"_s,
                {{u"name"_s, name}, {u"payload"_s, payload}, {u"executionContextId"_s, world}});
    }

private slots:
    void init()
    {
        m_page = std::make_unique<ScriptedPage>();
        m_page->scripts = {
                {u"DOM.getDocument"_s,
                 [](const QJsonObject &) {
                     return ScriptedPage::Answer{{{u"root"_s, QJsonObject{{u"nodeId"_s, 1}}}}};
                 }},
                {u"Runtime.evaluate"_s,
                 [](const QJsonObject &params) {
                     const QString number =
                             params.value("expression"_L1).toString().section(u'(', 1).chopped(1);
                     return ScriptedPage::Answer{
                             {{u"result"_s, QJsonObject{{u"objectId"_s, number}}}}};
                 }},
                {u"DOM.requestNode"_s,
                 [](const QJsonObject &params) {
                     const int element = params.value("objectId"_L1).toString().toInt();
                     return ScriptedPage::Answer{{{u"nodeId"_s, 100 + element}}};
                 }},
        };
        m_inspector = std::make_unique<PageInspector>(m_page.get());
        m_inspector->start();
    }
    void cleanup()
    {
        for (const QString &method : m_page->sentMethods())
            QVERIFY(!method.startsWith("Network."_L1));
        m_inspector.reset();
    }

    void mouseReportsOfHiddenTabs()
    {
        startClock(10s);
        m_page->answerAll();
        report(1, {10, 10, 50, 50}, {}, 1, 1, true);
        m_page->answerAll();
        QCOMPARE(m_inspector->nodeId(), 101);
        m_inspector->setMouseEnabled(false);
        report(2, {70, 70, 90, 90}, {}, 1, 2, true);
        m_page->answerAll();
        QCOMPARE(m_inspector->nodeId(), 101);
        QCOMPARE(m_inspector->box(), QRectF(10, 10, 50, 50));
        m_inspector->setMouseEnabled(true);
        // Still from before the tab came forward.
        report(2, {70, 70, 90, 90}, {}, 1, 3, true);
        m_page->answerAll();
        QCOMPARE(m_inspector->nodeId(), 101);
        // Real movement in the shown tab counts again.
        report(3, {70, 70, 90, 90}, {}, 1, 20000, true);
        m_page->answerAll();
        QCOMPARE(m_inspector->nodeId(), 103);
    }

    void queuedAttributesCannotOvertakeTheirPredecessor()
    {
        m_page->answerAll();
        QSignalSpy attributes(m_inspector.get(), &PageInspector::attributesRead);
        m_inspector->requestAttributes({7});
        m_inspector->requestAttributes({7});
        QCOMPARE(m_page->waiting.size(), 1);
        const auto first = m_page->waiting.takeFirst();
        m_page->scripts[u"DOM.getAttributes"_s] = [](const QJsonObject &) {
            return ScriptedPage::Answer{
                    {{u"attributes"_s, QJsonArray{u"style"_s, u"color: blue"_s}}}};
        };
        m_page->answersAtOnce = true;
        m_page->answer(first.id, {{{u"attributes"_s,
                                  QJsonArray{u"style"_s, u"color: red"_s}}}});
        QCOMPARE(attributes.count(), 2);
        QCOMPARE(attributes.last().at(1).toJsonObject().value(u"attributes"_s).toArray(),
                 QJsonArray({u"style"_s, u"color: blue"_s}));
    }

    void hiddenWhileMouseNodeIsBeingIdentified()
    {
        m_page->answerAll();
        report(1, {}, {}, 1, 1, true);
        m_page->answerAll();
        QCOMPARE(m_inspector->nodeId(), 101);
        report(2, {}, {}, 1, 2, true);
        QVERIFY(!m_page->waiting.isEmpty());
        m_inspector->setMouseEnabled(false);
        m_page->answerAll();
        QCOMPARE(m_inspector->nodeId(), 101);
    }

    void start()
    {
        QCOMPARE(m_page->sentMethods(),
                 QStringList({u"DOM.enable"_s, u"CSS.enable"_s, u"Page.enable"_s,
                              u"Runtime.enable"_s, u"Runtime.addBinding"_s, u"Performance.enable"_s,
                              u"Page.addScriptToEvaluateOnNewDocument"_s,
                              u"Page.getLayoutMetrics"_s, u"DOM.getDocument"_s}));
        const QJsonObject script =
                m_page->sentParams(u"Page.addScriptToEvaluateOnNewDocument"_s).constFirst();
        QVERIFY(script.value("source"_L1).toString().contains("wakabaReport(text)"_L1));
        QCOMPARE(script.value("runImmediately"_L1), true);
        // The binding belongs to the script's world only.
        const QJsonObject binding = m_page->sentParams(u"Runtime.addBinding"_s).constFirst();
        QCOMPARE(binding.value("executionContextName"_L1), script.value("worldName"_L1));
        QCOMPARE(m_page->sentParams(u"DOM.getDocument"_s).constFirst(),
                 QJsonObject({{u"depth"_s, -1}, {u"pierce"_s, true}}));

        QCOMPARE(m_page->sentParams(u"DOM.enable"_s).constFirst(),
                 QJsonObject({{u"includeWhitespace"_s, u"all"_s}}));

        QSignalSpy read(m_inspector.get(), &PageInspector::documentRead);
        QVERIFY(!m_inspector->stylesReady());
        m_page->answerAll();
        QCOMPARE(read.count(), 1);
        QVERIFY(m_inspector->stylesReady());
    }

    void whatTheScriptTellsBesides()
    {
        m_page->answerAll();
        QSignalSpy background(m_inspector.get(), &PageInspector::backgroundChanged);
        binding(u"wakabaReport"_s,
                u"{\"element\":1,\"byMouse\":true,\"box\":[0,0,1,1],\"scroll\":[0,0],"
                "\"view\":[8,6],\"page\":[8,6],\"pixelRatio\":1,\"background\":\"rgb(1, 2, 3)\"}"_s);
        QCOMPARE(background.count(), 1);
        QCOMPARE(m_inspector->background(), u"rgb(1, 2, 3)"_s);
        QVERIFY(m_inspector->isPointedByMouse());
        report(2);
        QVERIFY(!m_inspector->isPointedByMouse());
    }

    void nothingInTheMiddle()
    {
        m_page->answerAll();
        int answers = 0;
        m_page->scripts[u"Runtime.evaluate"_s] = [](const QJsonObject &) {
            return ScriptedPage::Answer();
        };
        m_inspector->middleOfView(this, [&](int nodeId, double) {
            ++answers;
            QCOMPARE(nodeId, 0);
        });
        m_page->answerAll();
        QCOMPARE(answers, 1);
    }

    void missingParts()
    {
        QSignalSpy failed(m_inspector.get(), &PageInspector::setupFailed);
        m_page->scripts[u"CSS.enable"_s] = [](const QJsonObject &) {
            return ScriptedPage::Answer{.refusal = u"'CSS.enable' wasn't found"_s};
        };
        m_page->answerAll();
        QCOMPARE(failed.count(), 1);
        QCOMPARE(failed[0][0].toString(), u"CSS.enable"_s);
        QVERIFY(!m_inspector->stylesReady());
    }

    void pointedElement()
    {
        m_page->answerAll();
        QSignalSpy nodes(m_inspector.get(), &PageInspector::nodeIdChanged);
        report(1);
        // The box doesn't wait for the node.
        QCOMPARE(m_inspector->box(), QRectF(40, 40, 600, 120));
        QCOMPARE(m_inspector->nodeId(), 0);
        QCOMPARE(m_page->sent.last().params.value("contextId"_L1), 9);
        m_page->answerAll();
        QCOMPARE(m_inspector->nodeId(), 101);
        // The same element elsewhere is no new question.
        const qsizetype asked = m_page->sent.size();
        QCOMPARE(m_page->sentMethods().count(u"Performance.getMetrics"_s), 1);
        report(1, {40, 10, 600, 120}, {0, 30});
        QCOMPARE(m_page->sent.size(), asked);
        QCOMPARE(m_inspector->box(), QRectF(40, 10, 600, 120));
        QCOMPARE(m_inspector->scroll(), QPointF(0, 30));
        QCOMPARE(m_inspector->viewSize(), QSizeF(800, 600));
        QCOMPARE(m_inspector->pageSize(), QSizeF(800, 3000));
        QCOMPARE(nodes.count(), 1);
        report(0);
        QCOMPARE(m_inspector->nodeId(), 0);
        QCOMPARE(m_inspector->box(), QRectF());
    }

    void fastMouseShowsOnlyTheLastElement()
    {
        m_page->answerAll();
        QSignalSpy nodes(m_inspector.get(), &PageInspector::nodeIdChanged);
        report(1);
        m_page->answerNext();
        report(2);
        report(3);
        m_page->answerAll();
        QCOMPARE(m_inspector->nodeId(), 103);
        QCOMPARE(nodes.count(), 1);
    }

    // Choices are told in the time of the page, and what came before them is ignored.
    void choices()
    {
        m_page->scripts[u"DOM.resolveNode"_s] = [](const QJsonObject &params) {
            const QString id = QString::number(params.value("nodeId"_L1).toInt() - 100);
            return ScriptedPage::Answer{{{u"object"_s, QJsonObject{{u"objectId"_s, id}}}}};
        };
        startClock(100s);
        m_page->answerAll();
        report(1, {0, 0, 1, 1}, {}, 1, 50000);
        m_page->answerAll();
        QCOMPARE(m_inspector->nodeId(), 101);

        m_inspector->pointAt(102);
        m_page->answerAll();
        const double chosenAt = toldTime().toDouble();
        QVERIFY(chosenAt > 100000);
        // The mouse moved before. Only the element is out of date, not the rest.
        QSignalSpy nodes(m_inspector.get(), &PageInspector::nodeIdentified);
        report(2, {5, 5, 5, 5}, {0, 70}, 1, chosenAt - 1);
        m_page->answerAll();
        QCOMPARE(m_inspector->nodeId(), 101);
        QCOMPARE(m_inspector->box(), QRectF(0, 0, 1, 1));
        QCOMPARE(m_inspector->scroll(), QPointF(0, 70));
        QCOMPARE(nodes.count(), 0);
        // The answer to the choice, and then again something older.
        report(3, {9, 9, 9, 9}, {}, 1, chosenAt);
        m_page->answerAll();
        QCOMPARE(m_inspector->nodeId(), 103);
        report(4, {5, 5, 5, 5}, {}, 1, chosenAt - 1);
        m_page->answerAll();
        QCOMPARE(m_inspector->nodeId(), 103);
        QCOMPARE(m_inspector->box(), QRectF(9, 9, 9, 9));
        // The page has it wrong, so it hears again what was chosen, and when.
        QCOMPARE(toldTime().toDouble(), chosenAt);
        QCOMPARE(m_page->sentParams(u"Runtime.callFunctionOn"_s).last().value("objectId"_L1),
                 u"3"_s);
        report(5, {9, 9, 9, 9}, {}, 1, chosenAt);
        m_page->answerAll();
        // The chosen element moves on the page.
        report(5, {9, 1, 9, 9}, {}, 1, chosenAt);
        QCOMPARE(m_inspector->box(), QRectF(9, 1, 9, 9));
        // The mouse moves on.
        report(6, {5, 5, 5, 5}, {}, 1, chosenAt + 1);
        m_page->answerAll();
        QCOMPARE(m_inspector->nodeId(), 106);
    }

    // The document is read again before the page has answered to the choice. What was
    // pointed at before doesn't come back.
    void choiceLostWithItsNode()
    {
        startClock(100s);
        m_page->answerAll();
        report(1, {0, 0, 1, 1}, {}, 1, 50000);
        m_page->answerAll();
        m_inspector->pointAt(102);
        m_page->event(u"DOM.documentUpdated"_s);
        m_page->answerAll();
        QCOMPARE(m_inspector->nodeId(), 0);
        QCOMPARE(m_inspector->box(), QRectF());
        report(2, {0, 0, 1, 1}, {}, 1, 200000);
        m_page->answerAll();
        QCOMPARE(m_inspector->nodeId(), 102);
    }

    // The page took the chosen element away: what the page points at counts again, and no box
    // stays around nothing.
    void chosenElementGone_data()
    {
        QTest::addColumn<int>("chosen");
        QTest::newRow("the pointed one") << 101;
        QTest::newRow("another one") << 105;
    }

    void chosenElementGone()
    {
        QFETCH(int, chosen);
        m_page->scripts[u"DOM.resolveNode"_s] = [](const QJsonObject &) {
            return ScriptedPage::Answer{.refusal = u"Could not find node with given id"_s};
        };
        startClock(100s);
        m_page->answerAll();
        report(1, {0, 0, 1, 1}, {}, 1, 50000);
        m_page->answerAll();
        QCOMPARE(m_inspector->nodeId(), 101);
        m_inspector->pointAt(chosen);
        QSignalSpy identified(m_inspector.get(), &PageInspector::nodeIdentified);
        // Under the mouse that rests.
        report(2, {5, 5, 5, 5}, {}, 1, 50000);
        m_page->answerAll();
        QVERIFY(identified.count() > 0);
        QCOMPARE(m_inspector->nodeId(), 102);
        QCOMPARE(m_inspector->box(), QRectF(5, 5, 5, 5));
        // Or nothing is.
        m_inspector->pointAt(102);
        report(0, {}, {}, 1, 50000);
        m_page->answerAll();
        QCOMPARE(m_inspector->nodeId(), 0);
        QCOMPARE(m_inspector->box(), QRectF());
    }

    // The document changes while the page's clock is being asked for.
    void clockIsAskedAgain()
    {
        m_page->scripts[u"DOM.resolveNode"_s] = [](const QJsonObject &) {
            return ScriptedPage::Answer{{{u"object"_s, QJsonObject{{u"objectId"_s, u"1"_s}}}}};
        };
        startClock(1000s);
        m_page->answerAll();
        report(1);
        m_page->event(u"DOM.documentUpdated"_s);
        m_page->answerAll();
        m_inspector->pointAt(105);
        m_page->answerAll();
        QVERIFY(toldTime().toDouble() > 1000000);
    }

    // Each page has a clock of its own. Without one, the page takes the time itself.
    void clocks()
    {
        m_page->scripts[u"DOM.resolveNode"_s] = [](const QJsonObject &) {
            return ScriptedPage::Answer{{{u"object"_s, QJsonObject{{u"objectId"_s, u"1"_s}}}}};
        };
        startClock(1000s);
        m_page->answerAll();
        report(1);
        m_page->answerAll();
        m_inspector->pointAt(105);
        m_page->answerAll();
        QVERIFY(toldTime().toDouble() > 1000000);

        m_page->event(u"Runtime.executionContextsCleared"_s);
        startClock(10s);
        m_page->event(u"DOM.documentUpdated"_s);
        m_page->answerAll();
        // An early time in the new page is not from before a choice in the last one.
        report(1, {0, 0, 1, 1}, {}, 1, 5);
        m_page->answerAll();
        QCOMPARE(m_inspector->nodeId(), 101);
        m_inspector->pointAt(105);
        m_page->answerAll();
        QVERIFY(toldTime().toDouble() < 1000000);

        m_page->event(u"Runtime.executionContextsCleared"_s);
        m_page->scripts.remove(u"Performance.getMetrics"_s);
        m_page->event(u"DOM.documentUpdated"_s);
        m_page->answerAll();
        report(1);
        m_page->answerAll();
        m_inspector->pointAt(105);
        m_page->answerAll();
        QVERIFY(toldTime().isNull());
        report(2, {0, 0, 1, 1}, {}, 1, 7);
        m_page->answerAll();
        QCOMPARE(m_inspector->nodeId(), 102);
    }

    void elementBeforeTheDocument()
    {
        report(1);
        QCOMPARE(m_page->sentMethods().count(u"Runtime.evaluate"_s), 0);
        m_page->answerAll();
        QCOMPARE(m_inspector->nodeId(), 101);
    }

    // The source is often there before the page reports for the first time.
    void askedBeforeTheFirstReport()
    {
        m_page->scripts.insert(u"DOM.resolveNode"_s, [](const QJsonObject &params) {
            const QString id = QString::number(params.value("nodeId"_L1).toInt());
            return ScriptedPage::Answer{{{u"object"_s, QJsonObject{{u"objectId"_s, id}}}}};
        });
        const auto called = [&] {
            QStringList nodes;
            for (const QJsonObject &params : m_page->sentParams(u"Runtime.callFunctionOn"_s))
                nodes << params.value("objectId"_L1).toString();
            return nodes;
        };
        m_page->answerAll();
        m_inspector->pointAt(5);
        m_inspector->pointAt(6);
        m_page->answerAll();
        QCOMPARE(called(), QStringList());
        report(0);
        m_page->answerAll();
        QCOMPARE(called(), (QStringList{u"5"_s, u"6"_s}));
        report(1);
        m_page->answerAll();
        QCOMPARE(called().size(), 2);

        // These ids mean nothing to the next page.
        m_page->event(u"Runtime.executionContextsCleared"_s);
        m_inspector->pointAt(7);
        m_page->event(u"Runtime.executionContextsCleared"_s);
        report(0);
        m_page->answerAll();
        QCOMPARE(called().size(), 2);
    }

    void reportsOfOthers()
    {
        m_page->answerAll();
        binding(u"somethingElse"_s, u"{}"_s);
        for (const QString &text : {u""_s, u"{}"_s, u"[]"_s, u"{\"element\":1}"_s})
            binding(u"wakabaReport"_s, text);
        m_page->answerAll();
        QCOMPARE(m_inspector->nodeId(), 0);
        QCOMPARE(m_inspector->box(), QRectF());
    }

    void newPage()
    {
        m_page->answerAll();
        report(1);
        m_page->answerAll();
        report(2);
        const int late = m_page->waiting.takeFirst().id;

        QSignalSpy left(m_inspector.get(), &PageInspector::pageLeft);
        QSignalSpy read(m_inspector.get(), &PageInspector::documentRead);
        m_page->event(u"Runtime.executionContextsCleared"_s);
        QCOMPARE(left.count(), 1);
        QCOMPARE(m_inspector->nodeId(), 0);
        QCOMPARE(m_inspector->box(), QRectF());
        m_page->answer(late, {{{u"result"_s, QJsonObject{{u"objectId"_s, u"2"_s}}}}});
        QCOMPARE(m_page->waiting.size(), 0);

        m_page->event(u"DOM.documentUpdated"_s);
        m_page->answerAll();
        QCOMPARE(read.count(), 1);
        // Counting starts again in the new page, and the same number is another element.
        report(1);
        m_page->answerAll();
        QCOMPARE(m_inspector->nodeId(), 101);
    }

    void onlyTheNewestDocumentCounts()
    {
        QSignalSpy read(m_inspector.get(), &PageInspector::documentRead);
        const QList<ScriptedPage::Request> old = std::exchange(m_page->waiting, {});
        m_page->event(u"DOM.documentUpdated"_s);
        for (const ScriptedPage::Request &request : old)
            m_page->answer(request.id, {{{u"root"_s, QJsonObject{{u"nodeId"_s, 666}}}}});
        QCOMPARE(read.count(), 0);
        m_page->answerAll();
        QCOMPARE(read.count(), 1);
        QCOMPARE(read[0][0].toJsonObject()["root"_L1]["nodeId"_L1], 1);
        // Requests about the connection are not lost with a page.
        QVERIFY(m_inspector->stylesReady());
    }

    void expiredIds()
    {
        m_page->answerAll();
        report(4);
        m_page->answerAll();
        QSignalSpy left(m_inspector.get(), &PageInspector::pageLeft);
        QSignalSpy expired(m_inspector.get(), &PageInspector::idsExpired);
        QSignalSpy events(m_inspector.get(), &PageInspector::domEvent);
        m_page->event(u"DOM.documentUpdated"_s);
        QCOMPARE(expired.count(), 1);
        QCOMPARE(events.count(), 1);
        QCOMPARE(left.count(), 0);
        QCOMPARE(m_inspector->nodeId(), 0);
        // The mouse is still there, so the element is found again without a new report.
        m_page->answerAll();
        QCOMPARE(m_inspector->nodeId(), 104);
    }

    void eventsArePassedOnUnchanged()
    {
        m_page->answerAll();
        QSignalSpy events(m_inspector.get(), &PageInspector::domEvent);
        const QJsonObject params{
                {u"parentNodeId"_s, 3},
                {u"previousNodeId"_s, 0},
                {u"node"_s, QJsonObject{{u"nodeId"_s, 5}, {u"childNodeCount"_s, 2}}}};
        m_page->event(u"DOM.childNodeInserted"_s, params);
        m_page->event(u"CSS.styleSheetAdded"_s);
        QCOMPARE(events.count(), 1);
        QCOMPARE(events[0][0].toString(), u"DOM.childNodeInserted"_s);
        QCOMPARE(events[0][1].toJsonObject(), params);
        // Its children are missing.
        QCOMPARE(m_page->sent.last().method, u"DOM.requestChildNodes"_s);
        QCOMPARE(m_page->sent.last().params.value("nodeId"_L1), 5);
    }

    void askingForTheDocument()
    {
        const auto asked = [this] { return m_page->sentParams(u"DOM.getDocument"_s).size(); };
        m_inspector->requestDocument();
        QCOMPARE(asked(), 1);
        QSignalSpy read(m_inspector.get(), &PageInspector::documentRead);
        QSignalSpy expired(m_inspector.get(), &PageInspector::idsExpired);
        m_page->answerAll();
        m_inspector->requestDocument();
        QCOMPARE(expired.count(), 1);
        m_page->answerAll();
        QCOMPARE(read.count(), 2);
        // Someone who asks because of a new page gets the one answer that is coming anyway.
        connect(m_inspector.get(), &PageInspector::domEvent, m_inspector.get(),
                &PageInspector::requestDocument);
        m_page->event(u"DOM.documentUpdated"_s);
        QCOMPARE(asked(), 3);
        m_page->answerAll();
        QCOMPARE(read.count(), 3);
    }

    void askingForChildren()
    {
        const auto asked = [this] { return m_page->sentParams(u"DOM.requestChildNodes"_s).size(); };
        m_page->answerAll();
        // Whoever keeps the tree sees the same gap.
        connect(m_inspector.get(), &PageInspector::domEvent, m_inspector.get(),
                [this] { m_inspector->requestChildren(5); });
        m_page->event(u"DOM.childNodeInserted"_s,
                      {{u"node"_s, QJsonObject{{u"nodeId"_s, 5}, {u"childNodeCount"_s, 2}}}});
        QCOMPARE(asked(), 1);
        m_page->answerAll();
        m_inspector->requestChildren(5);
        QCOMPARE(asked(), 2);
    }

    void askingForAttributes()
    {
        const auto asked = [this] { return m_page->sentParams(u"DOM.getAttributes"_s).size(); };
        m_page->answerAll();
        const QJsonObject result{{u"attributes"_s, QJsonArray{u"style"_s, u"color: red"_s}}};
        m_page->scripts[u"DOM.getAttributes"_s] = [&](const QJsonObject &) {
            return ScriptedPage::Answer{result};
        };
        QSignalSpy read(m_inspector.get(), &PageInspector::attributesRead);
        m_inspector->requestAttributes({5, 6});
        // Changed again, many times: once more is enough, but not less.
        for (int i = 0; i < 10; ++i)
            m_inspector->requestAttributes({5});
        QCOMPARE(asked(), 2);
        m_page->answerAll();
        QCOMPARE(asked(), 3);
        QCOMPARE(read.count(), 3);
        QCOMPARE(read[0], QVariantList({5, result}));
        QCOMPARE(read[1], QVariantList({6, result}));
        // An answer that never came because of a new page doesn't block the next question.
        m_inspector->requestAttributes({5});
        m_page->event(u"DOM.documentUpdated"_s);
        m_page->answerAll();
        m_inspector->requestAttributes({5});
        m_page->answerAll();
        QCOMPARE(read.count(), 4);
    }

    void pageTooDeepForOneMessage()
    {
        m_page->scripts[u"DOM.getDocument"_s] = [](const QJsonObject &params) {
            if (params.value("depth"_L1) == -1)
                return ScriptedPage::Answer{.refusal = u"CBOR: stack limit exceeded"_s};
            const QJsonObject cut{{u"nodeId"_s, 2}, {u"childNodeCount"_s, 1}};
            return ScriptedPage::Answer{
                    {{u"root"_s, QJsonObject{{u"nodeId"_s, 1}, {u"children"_s, QJsonArray{cut}}}}}};
        };
        QSignalSpy read(m_inspector.get(), &PageInspector::documentRead);
        m_page->answerAll();
        QCOMPARE(read.count(), 1);
        QCOMPARE(m_page->sentParams(u"DOM.requestChildNodes"_s).size(), 1);
        QCOMPARE(m_page->sentParams(u"DOM.requestChildNodes"_s)[0].value("nodeId"_L1), 2);
    }

    void zoom()
    {
        m_page->answerAll();
        double zoom = 1;
        m_page->scripts[u"Page.getLayoutMetrics"_s] = [&zoom](const QJsonObject &) {
            return ScriptedPage::Answer{{{u"cssVisualViewport"_s, QJsonObject{{u"zoom"_s, zoom}}}}};
        };
        m_page->scripts[u"DOM.getBoxModel"_s] = [](const QJsonObject &) {
            const QJsonArray quad{120, 150, 160, 150, 160, 200, 120, 200};
            return ScriptedPage::Answer{{{u"model"_s, QJsonObject{{u"border"_s, quad}}}}};
        };
        const QRectF box(120, 150, 40, 50);
        report(1, box, {120, 1000});
        // Another screen, the same zoom.
        report(1, box, {120, 1000}, 2);
        m_page->answerAll();
        QCOMPARE(m_inspector->box(), box);

        zoom = 1.5;
        report(1, box, {120, 1000}, 3);
        m_page->answerAll();
        QCOMPARE(m_inspector->zoom(), 1.5);
        QCOMPARE(m_inspector->box(), QRectF(180, 225, 60, 75));
        QRectF asked;
        m_inspector->boxOf(7, this, [&](QRectF b) { asked = b; });
        m_inspector->nodeAt({330, 310}, this, [](int) { });
        m_page->answerAll();
        QCOMPARE(asked, QRectF(180, 225, 60, 75));
        QCOMPARE(m_page->sentParams(u"DOM.getNodeForLocation"_s)[0],
                 QJsonObject({{u"x"_s, 340}, {u"y"_s, 1206}}));
    }
};

QTEST_GUILESS_MAIN(TestPageInspector)
#include "tst_pageinspector.moc"
