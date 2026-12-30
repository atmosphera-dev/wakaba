// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// What a real page takes from DevTools when somebody edits its source, in each kind of context.

#include "programfortests.h"

#include "pageview.h"
#include "protocoltransport.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>

#include <algorithm>
#include <optional>
#include <utility>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

// Asks the page of a view, and keeps what it tells by itself.
class PageTalk
{
public:
    explicit PageTalk(const PageView *view) : m_transport(view->transport())
    {
        m_transport->setReceiver([this](const QByteArray &json) {
            m_heard.append(QJsonDocument::fromJson(json).object());
        });
    }
    ~PageTalk() { m_transport->setReceiver({}); }
    Q_DISABLE_COPY_MOVE(PageTalk)

    std::optional<QJsonObject> ask(const QString &method, const QJsonObject &params = {})
    {
        // The window may still wait for answers to its own first ones.
        static int number = 1800000000;
        const int id = ++number;
        m_transport->send(
                QJsonDocument(
                        QJsonObject{{u"id"_s, id}, {u"method"_s, method}, {u"params"_s, params}})
                        .toJson(QJsonDocument::Compact));
        const auto isAnswer = [id](const QJsonObject &message) {
            return message.value("id"_L1).toInt() == id;
        };
        if (!waitFor([&] { return std::ranges::any_of(m_heard, isAnswer); })) {
            qWarning() << method << "was not answered";
            return std::nullopt;
        }
        const QJsonObject answer = *std::ranges::find_if(m_heard, isAnswer);
        if (answer.contains("error"_L1)) {
            qWarning() << method << answer.value("error"_L1)["message"_L1].toString();
            return std::nullopt;
        }
        return answer.value("result"_L1).toObject();
    }
    // What a script in the page itself gets.
    QJsonValue inPage(const QString &expression)
    {
        const auto result = ask(u"Runtime.evaluate"_s,
                                {{u"expression"_s, expression}, {u"returnByValue"_s, true}});
        return result ? (*result)["result"_L1]["value"_L1] : QJsonValue();
    }
    int nodeOf(const QString &selector)
    {
        const auto document = ask(u"DOM.getDocument"_s, {{u"depth"_s, -1}});
        const auto found =
                ask(u"DOM.querySelector"_s,
                    {{u"nodeId"_s, document ? (*document)["root"_L1]["nodeId"_L1].toInt() : 0},
                     {u"selector"_s, selector}});
        return found ? found->value("nodeId"_L1).toInt() : 0;
    }
    int textIn(int nodeId)
    {
        const auto node = ask(u"DOM.describeNode"_s, {{u"nodeId"_s, nodeId}, {u"depth"_s, 1}});
        const int text =
                node ? (*node)["node"_L1]["children"_L1][0]["backendNodeId"_L1].toInt() : 0;
        const auto known = ask(u"DOM.pushNodesByBackendIdsToFrontend"_s,
                               {{u"backendNodeIds"_s, QJsonArray{text}}});
        return known ? (*known)["nodeIds"_L1][0].toInt() : 0;
    }
    // Whether the page told of this by itself.
    bool heard(const QString &method, const QString &key, const QString &value) const
    {
        return waitFor([&] {
            return std::ranges::any_of(m_heard, [&](const QJsonObject &message) {
                return message.value("method"_L1) == method
                        && message.value("params"_L1)[key].toString() == value;
            });
        });
    }

private:
    std::shared_ptr<ProtocolTransport> m_transport;
    QList<QJsonObject> m_heard;
};

} // namespace

class TestPageEdits : public QObject
{
    Q_OBJECT

public:
    explicit TestPageEdits(Engine &engine) : m_engine(engine) { }

private:
    Engine &m_engine;
    PageServer m_server;

private slots:
    void init() { m_server.clear(); }

    void pageTakesEdits_data()
    {
        QTest::addColumn<int>("mode");
        QTest::newRow("no profile") << int(EntryKind::NoProfile);
        QTest::newRow("guest") << int(EntryKind::Guest);
        QTest::newRow("password profile") << int(EntryKind::Profile);
    }
    void pageTakesEdits()
    {
        QFETCH(int, mode);
        Program program(m_engine);
        const auto kind = EntryKind(mode);
        const QUuid id = kind == EntryKind::Profile ? program.addProfile(u"edits"_s) : QUuid();
        QCOMPARE(id.isNull(), kind != EntryKind::Profile);
        const BrowserWindow *window = program.windows->open(kind, id);
        QVERIFY(Program::isShown(window));
        if (kind == EntryKind::Profile)
            QVERIFY(Program::unlock(window));
        auto *view = Program::pageOf(window);
        QVERIFY(view);
        view->open(m_server.address(u"editing.html"_s));
        // The first page of a fresh password profile waits for many writes to the disk.
        QVERIFY(waitFor([&] { return view->title() == u"Editing" && !view->isLoading(); },
                        patience + 60'000));

        PageTalk page(view);
        const int heading = page.nodeOf(u"h1"_s);
        const int text = page.textIn(heading);
        QVERIFY(heading != 0 && text != 0);
        QVERIFY(page.ask(u"DOM.setNodeValue"_s,
                         {{u"nodeId"_s, text}, {u"value"_s, u"Lava lakes"_s}}));
        QCOMPARE(page.inPage(u"document.querySelector('h1').textContent"_s), u"Lava lakes"_s);
        QVERIFY(page.heard(u"DOM.characterDataModified"_s, u"characterData"_s, u"Lava lakes"_s));

        // An empty text is still there and can be filled again, and one beside another text
        // stays apart from it.
        QVERIFY(page.ask(u"DOM.setNodeValue"_s, {{u"nodeId"_s, text}, {u"value"_s, QString()}}));
        page.inPage(u"document.querySelector('h1').append('!')"_s);
        QVERIFY(page.ask(u"DOM.setNodeValue"_s, {{u"nodeId"_s, text}, {u"value"_s, u"Etna"_s}}));
        QCOMPARE(
                page.inPage(
                        u"[...document.querySelector('h1').childNodes].map(n => n.data).join('|')"_s),
                u"Etna|!"_s);

        const int link = page.nodeOf(u"a"_s);
        QVERIFY(page.ask(
                u"DOM.setAttributeValue"_s,
                {{u"nodeId"_s, link}, {u"name"_s, u"href"_s}, {u"value"_s, u"/form.html"_s}}));
        QVERIFY(page.inPage(u"document.querySelector('a').href"_s)
                        .toString()
                        .endsWith(u"/form.html"));
        QVERIFY(page.heard(u"DOM.attributeModified"_s, u"value"_s, u"/form.html"_s));

        const int styled = page.nodeOf(u"h1"_s);
        const auto styles = page.ask(u"CSS.getInlineStylesForNode"_s, {{u"nodeId"_s, styled}});
        QVERIFY(styles);
        const QJsonObject style = styles->value("inlineStyle"_L1).toObject();
        const QJsonObject edit{{u"styleSheetId"_s, style.value("styleSheetId"_L1)},
                               {u"range"_s, style.value("range"_L1)},
                               {u"text"_s, u"font-size: 60px"_s}};
        QVERIFY(page.ask(u"CSS.setStyleTexts"_s, {{u"edits"_s, QJsonArray{edit}}}));
        QCOMPARE(page.inPage(u"getComputedStyle(document.querySelector('h1')).fontSize"_s),
                 u"60px"_s);
    }
};

WAKABA_BROWSER_TEST_MAIN(TestPageEdits)

#include "tst_pageedits.moc"
