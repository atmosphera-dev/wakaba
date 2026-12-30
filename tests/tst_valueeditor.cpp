// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "valueeditor.h"

#include "domtree.h"
#include "editsteps.h"
#include "fakepage.h"
#include "pageinspector.h"
#include "scriptedpage.h"

#include <QSignalSpy>
#include <QTest>

#include <memory>
#include <optional>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestValueEditor : public QObject
{
    Q_OBJECT

private:
    // A page that takes texts and attributes as the browser does: it tells about the change
    // before it answers.
    struct Setup
    {
        Setup()
        {
            tree.setDocument(html.document());
            browser.scripts = {
                    {u"DOM.setNodeValue"_s,
                     [this](const QJsonObject &params) {
                         return take(html.setText(params.value("nodeId"_L1).toInt(),
                                                  params.value("value"_L1).toString()));
                     }},
                    {u"DOM.setAttributeValue"_s,
                     [this](const QJsonObject &params) {
                         return take(html.setAttribute(params.value("nodeId"_L1).toInt(),
                                                       params.value("name"_L1).toString(),
                                                       params.value("value"_L1).toString()));
                     }},
                    {u"DOM.resolveNode"_s,
                     [](const QJsonObject &) {
                         return ScriptedPage::Answer{
                                 .result = {{u"object"_s, QJsonObject{{u"objectId"_s, u"o"_s}}}}};
                     }},
                    // An address with a site in it, or without a scheme.
                    {u"Runtime.callFunctionOn"_s,
                     [](const QJsonObject &params) {
                         const QString address = params["arguments"_L1][0]["value"_L1].toString();
                         const bool good = !address.contains(u':') || QUrl(address).host() != u"";
                         return ScriptedPage::Answer{
                                 .result = {{u"result"_s, QJsonObject{{u"value"_s, good}}}}};
                     }},
            };
            // The first report tells which world the private one is.
            browser.event(u"Runtime.bindingCalled"_s,
                          {{u"name"_s, u"wakabaReport"_s},
                           {u"executionContextId"_s, 9},
                           {u"payload"_s,
                            u"{\"element\":0,\"box\":[0,0,0,0],\"scroll\":[0,0],"
                            "\"view\":[8,6],\"page\":[8,6],\"pixelRatio\":1}"_s}});
            browser.answerAll();
            browser.sent.clear();
        }

        ScriptedPage::Answer take(const FakePage::Event &event)
        {
            if (!refusal.isEmpty())
                return {.refusal = refusal};
            tell(event);
            // The page's own script changes it at once.
            if (answerOfThePage)
                tell(html.setText(text(), *answerOfThePage));
            return {};
        }
        void tell(const FakePage::Event &event) { tree.handleEvent(event.method, event.params); }

        int text() const { return html.find(u"h1"_s) + 1; }
        SourcePlace heading() const { return {text(), {}}; }
        SourcePlace link() const { return {html.find(u"a"_s), u"href"_s}; }
        QString shown(const SourcePlace &place) const
        {
            const DomNode *node = tree.node(place.node);
            return place.attribute.isEmpty() ? node->value : node->attributes.first().value;
        }
        QStringList sent() const
        {
            QStringList values;
            for (const ScriptedPage::Request &request : browser.sent)
                values << request.params.value("value"_L1).toString();
            return values;
        }

        FakePage html{
                u"<!DOCTYPE html><html><body><h1>One</h1><a href=\"/x\">Two</a></body></html>"_s};
        QString refusal;
        std::optional<QString> answerOfThePage;
        ScriptedPage browser;
        PageInspector inspector{&browser};
        DomTree tree;
        EditSteps steps{[this](int element) { return tree.nodeOf(element) != 0; }};
        ValueEditor editor{&inspector, &tree, &steps};
    };

private slots:
    void changesAndSteps()
    {
        Setup s;
        QSignalSpy told(&s.editor, &ValueEditor::elementChanged);
        s.editor.change(s.heading(), u"Lava"_s);
        QCOMPARE(told.first().first().toInt(), s.html.find(u"h1"_s));
        QVERIFY(s.editor.isChanged(s.html.find(u"h1"_s)));
        s.steps.endStep();
        s.editor.change(s.link(), u"/y"_s);
        s.browser.answerAll();
        QCOMPARE(s.shown(s.heading()), u"Lava"_s);
        QCOMPARE(s.shown(s.link()), u"/y"_s);

        s.steps.undo();
        s.browser.answerAll();
        QCOMPARE(s.shown(s.link()), u"/x"_s);
        QVERIFY(!s.editor.isChanged(s.html.find(u"a"_s)));
        s.steps.undo();
        s.browser.answerAll();
        QCOMPARE(s.shown(s.heading()), u"One"_s);
        QVERIFY(!s.steps.canUndo());
    }

    // Fast typing: the newest value arrives, those in between may be left out.
    void oneRequestAtATime()
    {
        Setup s;
        for (const QString &text : {u"L"_s, u"La"_s, u"Lav"_s, u"Lava"_s}) {
            s.editor.change(s.heading(), text);
            QCOMPARE(s.browser.waiting.size(), 1);
        }
        QCOMPARE(s.editor.value(s.heading()), u"Lava"_s);
        s.browser.answerAll();
        QCOMPARE(s.sent(), QStringList({u"L"_s, u"Lava"_s}));
        QCOMPARE(s.shown(s.heading()), u"Lava"_s);
        // All of it was one step.
        s.steps.undo();
        s.browser.answerAll();
        QCOMPARE(s.shown(s.heading()), u"One"_s);
    }

    void emptyAndBack()
    {
        Setup s;
        s.editor.change(s.heading(), QString());
        s.browser.answerAll();
        QCOMPARE(s.shown(s.heading()), QString());
        QVERIFY(s.steps.canUndo());
        s.editor.undo(s.heading());
        s.browser.answerAll();
        QCOMPARE(s.shown(s.heading()), u"One"_s);
        QVERIFY(!s.editor.isChanged(s.html.find(u"h1"_s)));
    }

    // Undo leads to what the page has by now, not to what it had once.
    void pageChangesItToo()
    {
        Setup s;
        s.editor.change(s.heading(), u"Lava"_s);
        s.browser.answerAll();
        s.steps.endStep();
        s.tell(s.html.setText(s.text(), u"Two"_s));
        QVERIFY(!s.editor.isChanged(s.html.find(u"h1"_s)));
        s.editor.change(s.heading(), u"Magma"_s);
        s.browser.answerAll();
        s.editor.undo(s.heading());
        s.browser.answerAll();
        QCOMPARE(s.shown(s.heading()), u"Two"_s);
    }

    // A page that always answers with its own text is not fought.
    void noLoop()
    {
        Setup s;
        s.answerOfThePage = u"Mine"_s;
        s.editor.change(s.heading(), u"Lava"_s);
        s.browser.answerAll();
        QCOMPARE(s.sent(), QStringList{u"Lava"_s});
        QCOMPARE(s.shown(s.heading()), u"Mine"_s);
    }

    // The page keeps the last address that made sense.
    void addressThatMakesNoSense()
    {
        Setup s;
        QSignalSpy remarked(&s.editor, &ValueEditor::remarked);
        QSignalSpy settled(&s.editor, &ValueEditor::settled);
        const auto last = [&] {
            return remarked.last().last().value<std::optional<SourceRemark>>();
        };
        s.editor.change(s.link(), u"https://"_s);
        QVERIFY(!s.editor.isSettled());
        s.browser.answerAll();
        QVERIFY(s.editor.isSettled());
        QCOMPARE(settled.size(), 1);
        QCOMPARE(s.shown(s.link()), u"/x"_s);
        QCOMPARE(s.editor.value(s.link()), u"https://"_s);
        QCOMPARE(last(), (SourceRemark{s.link(), SourceRemark::NoSite, u"https://"_s}));

        s.editor.change(s.link(), u"https://a.example"_s);
        s.browser.answerAll();
        QCOMPARE(s.shown(s.link()), u"https://a.example"_s);
        QCOMPARE(last(), std::nullopt);
        // Not the last one that made sense, but the one from before.
        s.editor.change(s.link(), u"http://?"_s);
        s.browser.answerAll();
        QCOMPARE(s.shown(s.link()), u"/x"_s);
        QCOMPARE(last()->kind, SourceRemark::NoAddress);
        QVERIFY(s.editor.isSettled());

        // Typed at another time, that is what was there then.
        s.editor.change(s.link(), u"/y"_s);
        s.browser.answerAll();
        s.steps.endStep();
        s.editor.change(s.link(), u"http"_s);
        s.browser.answerAll();
        s.editor.change(s.link(), u"http:"_s);
        s.browser.answerAll();
        QCOMPARE(s.shown(s.link()), u"/y"_s);
        s.steps.endStep();
        s.editor.change(s.link(), u"http:/"_s);
        s.browser.answerAll();
        QCOMPARE(s.shown(s.link()), u"/y"_s);

        // The page changes it itself, which takes back the wrong one.
        s.tell(s.html.setAttribute(s.link().node, u"href"_s, u"/z"_s));
        QCOMPARE(last()->kind, SourceRemark::Replaced);
        s.steps.endStep();
        s.editor.change(s.link(), u"http:"_s);
        s.browser.answerAll();
        s.steps.undo();
        s.browser.answerAll();
        QCOMPARE(last(), std::nullopt);
        QCOMPARE(s.shown(s.link()), u"/z"_s);
    }

    // What was typed while the page was asked counts.
    void addressTypedFast()
    {
        Setup s;
        QSignalSpy remarked(&s.editor, &ValueEditor::remarked);
        for (const QString &text : {u"https:"_s, u"https://"_s, u"https://a"_s})
            s.editor.change(s.link(), text);
        s.browser.answerAll();
        QCOMPARE(s.shown(s.link()), u"https://a"_s);
        QCOMPARE(remarked.size(), 0);
    }

    // What the page puts there afterwards counts, and what was typed can come back.
    void replacedByThePage()
    {
        Setup s;
        QSignalSpy remarked(&s.editor, &ValueEditor::remarked);
        const auto last = [&] {
            return remarked.last().last().value<std::optional<SourceRemark>>();
        };
        s.editor.change(s.heading(), u"Lava"_s);
        s.browser.answerAll();
        s.steps.endStep();
        QCOMPARE(remarked.size(), 0);
        s.tell(s.html.setText(s.text(), u"Two"_s));
        QCOMPARE(last(), (SourceRemark{s.heading(), SourceRemark::Replaced, u"Lava"_s}));
        // It goes on, but the words stay the same.
        s.tell(s.html.setText(s.text(), u"Three"_s));
        QCOMPARE(remarked.size(), 1);
        QCOMPARE(s.browser.waiting.size(), 0);

        // The page does it again, at once. That is told, and nothing else happens.
        s.browser.sent.clear();
        s.answerOfThePage = u"Four"_s;
        s.editor.putBack(s.heading());
        s.browser.answerAll();
        QCOMPARE(s.sent(), QStringList{u"Lava"_s});
        QCOMPARE(s.shown(s.heading()), u"Four"_s);
        QCOMPARE(last()->text, u"Lava"_s);

        s.answerOfThePage.reset();
        s.editor.putBack(s.heading());
        s.browser.answerAll();
        QCOMPARE(last(), std::nullopt);
        QCOMPARE(s.shown(s.heading()), u"Lava"_s);
        // Only once.
        s.editor.putBack(s.heading());
        QCOMPARE(s.browser.waiting.size(), 0);
        s.steps.undo();
        s.browser.answerAll();
        QCOMPARE(s.shown(s.heading()), u"Four"_s);
    }

    // Undo is an answer to it, too.
    void undoAfterReplacing()
    {
        Setup s;
        QSignalSpy remarked(&s.editor, &ValueEditor::remarked);
        s.editor.change(s.heading(), u"Lava"_s);
        s.browser.answerAll();
        s.tell(s.html.setText(s.text(), u"Two"_s));
        s.steps.undo();
        s.browser.answerAll();
        QCOMPARE(s.shown(s.heading()), u"Two"_s);
        QCOMPARE(remarked.last().last().value<std::optional<SourceRemark>>(), std::nullopt);
    }

    void refusedChange()
    {
        Setup s;
        s.refusal = u"no"_s;
        s.editor.change(s.link(), u"/y"_s);
        s.browser.answerAll();
        QCOMPARE(s.editor.value(s.link()), u"/x"_s);
        QVERIFY(!s.editor.isChanged(s.html.find(u"a"_s)));
        // The next one is sent all the same.
        s.refusal.clear();
        s.editor.change(s.heading(), u"Lava"_s);
        s.browser.answerAll();
        QCOMPARE(s.shown(s.heading()), u"Lava"_s);
    }

    void elementThatIsGone()
    {
        Setup s;
        s.editor.change(s.heading(), u"Lava"_s);
        s.browser.answerAll();
        s.tell(s.html.remove(s.html.find(u"h1"_s)));
        QVERIFY(!s.steps.canUndo());
        s.steps.undo();
        s.editor.change({s.html.find(u"a"_s), u"title"_s}, u"x"_s);
        QCOMPARE(s.browser.waiting.size(), 0);
    }

    // The same page is read again, and all ids are new.
    void newNodeIds()
    {
        Setup s;
        s.editor.change(s.heading(), u"Lava"_s);
        s.browser.answerAll();
        const auto shifted = [](auto self, QJsonObject node) -> QJsonObject {
            node["nodeId"_L1] = node["nodeId"_L1].toInt() + 1000;
            QJsonArray children;
            for (const QJsonValue &child : node["children"_L1].toArray())
                children.append(self(self, child.toObject()));
            if (!children.isEmpty())
                node["children"_L1] = children;
            return node;
        };
        QSignalSpy told(&s.editor, &ValueEditor::elementChanged);
        s.tree.setDocument(
                {{u"root"_s, shifted(shifted, s.html.document()["root"_L1].toObject())}});
        QCOMPARE(told.first().first().toInt(), s.html.find(u"h1"_s) + 1000);
        QVERIFY(s.editor.isChanged(s.html.find(u"h1"_s) + 1000));
        s.browser.sent.clear();
        s.steps.undo();
        QCOMPARE(s.browser.sent.first().params.value("nodeId"_L1).toInt(), s.text() + 1000);
        QCOMPARE(s.sent(), QStringList{u"One"_s});
    }

    void newPage()
    {
        Setup s;
        s.editor.change(s.heading(), u"Lava"_s);
        s.editor.clear();
        s.browser.answerAll();
        QVERIFY(!s.editor.isChanged(s.html.find(u"h1"_s)));
        s.editor.change(s.heading(), u"Magma"_s);
        s.browser.answerAll();
        QCOMPARE(s.shown(s.heading()), u"Magma"_s);
    }
};

QTEST_GUILESS_MAIN(TestValueEditor)

#include "tst_valueeditor.moc"
