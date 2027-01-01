// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "scriptedpage.h"
#include "protocolclient.h"

#include <QSignalSpy>
#include <QTest>

#include <memory>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestProtocolClient : public QObject
{
    Q_OBJECT

private:
    using Outcome = ProtocolReply::Outcome;

    ScriptedPage m_page;
    QList<ProtocolReply> m_replies;

    ProtocolClient::Callback remember()
    {
        return [this](const ProtocolReply &reply) { m_replies.append(reply); };
    }

private slots:
    void init()
    {
        m_page.scripts.clear();
        m_page.sent.clear();
        m_page.waiting.clear();
        m_page.answersAtOnce = false;
        m_replies.clear();
    }

    void requestsHaveTheirOwnIds()
    {
        ProtocolClient client(&m_page);
        client.send(u"DOM.enable"_s);
        client.request(u"DOM.getBoxModel"_s, {{u"nodeId"_s, 7}}, this, remember());
        QCOMPARE(m_page.sentMethods(), QStringList({u"DOM.enable"_s, u"DOM.getBoxModel"_s}));
        QVERIFY(m_page.sent[0].id != m_page.sent[1].id);
        QCOMPARE(m_page.sent[1].params, QJsonObject({{u"nodeId"_s, 7}}));
    }

    void answersFindTheirRequest()
    {
        ProtocolClient client(&m_page);
        int first = 0;
        int second = 0;
        client.request(u"A.a"_s, {}, this,
                       [&](const ProtocolReply &r) { first = r.result["n"_L1].toInt(); });
        client.request(u"A.b"_s, {}, this,
                       [&](const ProtocolReply &r) { second = r.result["n"_L1].toInt(); });
        m_page.answer(m_page.sent[1].id, {{{"n", 2}}});
        QCOMPARE(second, 2);
        QCOMPARE(first, 0);
        m_page.answer(m_page.sent[0].id, {{{"n", 1}}});
        QCOMPARE(first, 1);
        // Only once.
        m_page.answer(m_page.sent[0].id, {{{"n", 3}}});
        QCOMPARE(first, 1);
    }

    void refusal()
    {
        ProtocolClient client(&m_page);
        client.request(u"A.a"_s, {}, this, remember());
        m_page.answer(m_page.sent[0].id, {.refusal = u"No node found"_s});
        QCOMPARE(m_replies.size(), 1);
        QCOMPARE(m_replies[0].outcome, Outcome::Refused);
        QVERIFY(!m_replies[0].ok());
        QCOMPARE(m_replies[0].error, u"No node found"_s);
    }

    void answerFromInsideSend()
    {
        m_page.answersAtOnce = true;
        ProtocolClient client(&m_page);
        client.request(u"A.a"_s, {}, this, remember());
        QCOMPARE(m_replies.size(), 1);
        QVERIFY(m_replies[0].ok());
    }

    void events()
    {
        ProtocolClient client(&m_page);
        QSignalSpy events(&client, &ProtocolClient::eventReceived);
        m_page.event(u"DOM.documentUpdated"_s);
        m_page.event(u"DOM.attributeRemoved"_s, {{u"nodeId"_s, 3}});
        QCOMPARE(events.count(), 2);
        QCOMPARE(events[1][0].toString(), u"DOM.attributeRemoved"_s);
        QCOMPARE(events[1][1].toJsonObject(), QJsonObject({{u"nodeId"_s, 3}}));
    }

    void pageChangeEndsItsRequests()
    {
        ProtocolClient client(&m_page);
        client.request(u"A.page"_s, {}, this, remember());
        bool enabled = false;
        client.request(
                u"A.enable"_s, {}, this, [&](const ProtocolReply &reply) { enabled = reply.ok(); },
                ProtocolClient::Lifetime::Connection);
        client.dropPageRequests();
        QCOMPARE(m_replies.size(), 1);
        QCOMPARE(m_replies[0].outcome, Outcome::PageGone);

        m_page.answerAll();
        QCOMPARE(m_replies.size(), 1);
        QVERIFY(enabled);
    }

    void askingAgainWhileThePageChanges()
    {
        ProtocolClient client(&m_page);
        client.request(u"A.old"_s, {}, this, [&](const ProtocolReply &reply) {
            m_replies.append(reply);
            client.request(u"A.new"_s, {}, this, remember());
        });
        client.dropPageRequests();
        QCOMPARE(m_replies.size(), 1);
        m_page.answerAll();
        QCOMPARE(m_replies.size(), 2);
        QCOMPARE(m_replies[0].outcome, Outcome::PageGone);
        QCOMPARE(m_replies[1].outcome, Outcome::Answered);
    }

    void nobodyIsCalledAfterTheEnd()
    {
        auto client = std::make_unique<ProtocolClient>(&m_page);
        auto asker = std::make_unique<QObject>();
        client->request(u"A.a"_s, {}, asker.get(), remember());
        client->request(u"A.b"_s, {}, asker.get(), remember());
        asker.reset();
        m_page.answerNext();
        client->dropPageRequests();
        client->request(u"A.c"_s, {}, this, remember());
        client.reset();
        m_page.answerAll();
        m_page.event(u"DOM.documentUpdated"_s);
        QCOMPARE(m_replies.size(), 0);
    }

    void unusableMessagesAreIgnoredSilently()
    {
        static int printed;
        printed = 0;
        const auto before = qInstallMessageHandler(
                [](QtMsgType, const QMessageLogContext &, const QString &) { ++printed; });
        {
            ProtocolClient client(&m_page);
            QSignalSpy events(&client, &ProtocolClient::eventReceived);
            client.request(u"A.a"_s, {}, this, remember());
            for (const char *text :
                 {"", "secret", "[1,2]", "{}", R"({"id":999,"result":{}})", R"({"id":"1"})",
                  R"({"sessionId":"x","id":1,"result":{}})",
                  R"({"sessionId":"x","method":"DOM.documentUpdated","params":{}})"}) {
                m_page.receiveText(text);
            }
            QCOMPARE(events.count(), 0);
            QCOMPARE(m_replies.size(), 0);
            m_page.answer(m_page.sent[0].id, {.refusal = u"secret"_s});
            QCOMPARE(m_replies.size(), 1);
        }
        qInstallMessageHandler(before);
        QCOMPARE(printed, 0);
    }
};

QTEST_GUILESS_MAIN(TestProtocolClient)
#include "tst_protocolclient.moc"
