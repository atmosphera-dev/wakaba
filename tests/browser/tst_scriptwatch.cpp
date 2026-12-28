// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "scriptwatch.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

// The page is session "". Whoever is in busy doesn't answer.
class TestScriptWatch : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<ScriptWatch> m_watch;
    QStringList m_frames;
    QStringList m_busy;
    QStringList m_ended;
    QStringList m_disabled;
    QHash<QString, int> m_owed;
    int m_requests = 0;

    // As the engine writes it: the method or the number first, the session last.
    static QByteArray event(const QString &method, const QJsonObject &params,
                            const QString &session = {})
    {
        const QByteArray end =
                session.isEmpty() ? "}"_ba : ",\"sessionId\":\"" + session.toLatin1() + "\"}";
        return "{\"method\":\"" + method.toLatin1()
                + "\",\"params\":" + QJsonDocument(params).toJson(QJsonDocument::Compact) + end;
    }
    void answer(const QString &session, int id)
    {
        const QByteArray end =
                session.isEmpty() ? "}"_ba : ",\"sessionId\":\"" + session.toLatin1() + "\"}";
        QVERIFY(m_watch->receive("{\"id\":" + QByteArray::number(id) + ",\"result\":{}" + end));
    }
    void attach(const QString &session, const QString &parent = {})
    {
        QVERIFY(m_watch->receive(
                event(u"Target.attachedToTarget"_s, {{u"sessionId"_s, session}}, parent)));
    }
    void ownFrame(const QString &session)
    {
        const QJsonObject context{
                {u"auxData"_s, QJsonObject{{u"frameId"_s, u"frame/"_s + session}}}};
        QVERIFY(!m_watch->receive(
                event(u"Runtime.executionContextCreated"_s, {{u"context"_s, context}}, session)));
    }
    void opening(const QString &session)
    {
        // The browser can report the dialog on the root session, even for a remote frame.
        QVERIFY(m_watch->receive(
                event(u"Page.javascriptDialogOpening"_s,
                      {{u"frameId"_s, u"frame/"_s + session}, {u"type"_s, u"alert"_s}})));
    }
    void question(const QString &session = {}) { opening(session); }
    void refuse(const QString &session = {})
    {
        opening(session);
        m_watch->questionRefused();
    }
    void receive(const QByteArray &json)
    {
        const QJsonObject message = QJsonDocument::fromJson(json).object();
        const QString method = message.value("method"_L1).toString();
        const QString session = message.value("sessionId"_L1).toString();
        const int id = message.value("id"_L1).toInt();
        if (method == u"Runtime.enable") {
            ownFrame(session);
        } else if (method == u"Page.enable") {
            // No dialog until the test asks for one.
        } else if (method == u"Target.setAutoAttach") {
            // As in the engine: the frames come before the answer.
            for (const QString &frame : std::as_const(m_frames)) {
                const qsizetype cut = frame.lastIndexOf(u'/');
                if ((cut < 0 ? QString() : frame.left(cut)) == session)
                    attach(frame, session);
            }
        } else if (method == u"Runtime.getIsolateId") {
            ++m_requests;
            if (m_busy.contains(session)) {
                m_owed[session] = id;
                return;
            }
        } else if (method == u"Runtime.terminateExecution") {
            m_ended << session;
        } else if (method == u"Emulation.setScriptExecutionDisabled") {
            m_disabled << session;
        } else {
            QFAIL(json);
        }
        answer(session, id);
    }
    // Its script is done.
    void rest(const QString &session)
    {
        m_busy.removeOne(session);
        answer(session, m_owed.take(session));
    }

private slots:
    void init()
    {
        m_frames.clear();
        m_busy.clear();
        m_ended.clear();
        m_disabled.clear();
        m_owed.clear();
        m_requests = 0;
        m_watch = std::make_unique<ScriptWatch>([this](const QByteArray &json) { receive(json); },
                                                200ms);
    }

    void onlyWhoAsksIsEnded_data()
    {
        QTest::addColumn<QString>("asking");
        QTest::newRow("page") << QString();
        QTest::newRow("frame") << u"a"_s;
        QTest::newRow("frame in a frame") << u"a/b"_s;
    }

    void onlyWhoAsksIsEnded()
    {
        QFETCH(QString, asking);
        m_frames = {u"a"_s, u"a/b"_s, u"c"_s};
        m_watch->connected();
        m_busy = {asking};
        question(asking);
        m_watch->beImpatient();
        for (int i = 0; i < 1000 && m_ended.isEmpty(); ++i)
            refuse(asking);
        QCOMPARE(m_ended, {asking});
        // It takes a while. One order is enough.
        for (int i = 0; i < 1000; ++i)
            refuse(asking);
        QCOMPARE(m_ended, {asking});

        rest(asking);
        QTest::qWait(400);
        QCOMPARE(m_ended, {asking});
        // The next loop is another one.
        m_busy = {asking};
        for (int i = 0; i < 1000 && m_ended.size() < 2; ++i)
            refuse(asking);
        QCOMPARE(m_ended, QStringList({asking, asking}));
    }

    void hopeless_data()
    {
        QTest::addColumn<QString>("asking");
        QTest::newRow("page") << QString();
        QTest::newRow("frame") << u"a"_s;
    }

    void hopeless()
    {
        QFETCH(QString, asking);
        m_frames = {u"a"_s};
        m_watch->connected();
        QSignalSpy hopeless(m_watch.get(), &ScriptWatch::pageHopeless);
        const auto loop = [&] {
            m_busy = {asking};
            const qsizetype before = m_ended.size();
            for (int i = 0; i < 1000 && m_ended.size() == before; ++i)
                refuse(asking);
            rest(asking);
        };
        loop();
        loop();
        // The user can always start anew.
        m_watch->beImpatient();
        loop();
        loop();
        QCOMPARE(hopeless.size() + m_disabled.size(), 0);
        loop();
        QCOMPARE(m_ended.size(), 5);
        QCOMPARE(hopeless.size(), asking.isEmpty() ? 1 : 0);
        QCOMPARE(m_disabled, asking.isEmpty() ? QStringList() : QStringList(asking));
    }

    // Between the messages of a page that works, the script comes to its end.
    void manyScripts()
    {
        m_watch->connected();
        for (int i = 0; i < 100; ++i) {
            m_busy = {u""_s};
            refuse();
            rest({});
        }
        QTest::qWait(400);
        QCOMPARE(m_ended, QStringList());
    }

    // It does something between its messages, or never asks again.
    void slowScript()
    {
        m_watch->connected();
        m_busy = {u""_s};
        question();
        // The user may read as long as they like.
        QTest::qWait(400);
        QCOMPARE(m_ended, QStringList());
        m_watch->beImpatient();
        refuse();
        QTRY_COMPARE(m_ended, QStringList(QString()));
    }

    void leaving()
    {
        m_frames = {u"a"_s};
        m_watch->connected();
        m_watch->endScripts();
        m_busy = {u"a"_s};
        question(u"a"_s);
        m_watch->endScripts();
        QCOMPARE(m_ended, {u"a"_s});
    }

    // The frames that come later are known, and those that are gone are not asked.
    void framesComeAndGo()
    {
        m_watch->connected();
        question();
        attach(u"later"_s);
        m_busy = {u"later"_s};
        question(u"later"_s);
        QVERIFY(m_watch->receive(
                event(u"Target.detachedFromTarget"_s, {{u"sessionId"_s, u"later"_s}})));
        m_watch->endScripts();
        QCOMPARE(m_ended, QStringList());
        const int before = m_requests;
        question();
        QCOMPARE(m_requests, before + 1);

        // The script of one that is just coming may be the one that asks.
        m_busy = {u""_s, u"new"_s};
        question();
        attach(u"new"_s);
        // Busy is not ownership: this new frame hasn't asked anything.
        QVERIFY(!m_owed.contains(u"new"_s));
        question(u"new"_s);
        QVERIFY(m_owed.contains(u"new"_s));
    }

    void pageIsBusy()
    {
        m_frames = {u"a"_s};
        m_watch->connected();
        QSignalSpy changed(m_watch.get(), &ScriptWatch::pageBusyChanged);
        m_busy = {u"a"_s};
        question(u"a"_s);
        QVERIFY(!m_watch->isPageBusy());
        rest(u"a"_s);
        changed.clear();
        m_busy = {u""_s};
        question();
        QVERIFY(m_watch->isPageBusy());
        QCOMPARE(changed.size(), 1);
        rest({});
        QVERIFY(!m_watch->isPageBusy());
        QCOMPARE(changed.size(), 2);

        m_busy = {u""_s};
        question();
        m_watch->pageStarted();
        QVERIFY(!m_watch->isPageBusy());
        question();
        m_watch->disconnected();
        QVERIFY(!m_watch->isPageBusy());
        QCOMPARE(changed.size(), 6);
    }

    void otherBusyProcess_data()
    {
        QTest::addColumn<QString>("asking");
        QTest::newRow("page asks") << QString();
        QTest::newRow("frame asks") << u"a"_s;
    }

    void otherBusyProcess()
    {
        QFETCH(QString, asking);
        m_frames = {u"a"_s, u"b"_s};
        m_watch->connected();
        m_busy = {QString(), u"a"_s, u"b"_s};
        question(asking);
        m_watch->beImpatient();
        for (int i = 0; i < ScriptWatch::messagesOfALoop; ++i)
            refuse(asking);
        QCOMPARE(m_ended, QStringList{asking});
        QCOMPARE(m_owed.size(), 1);
        QVERIFY(m_owed.contains(asking));
        rest(asking);
        QTest::qWait(400);
        QCOMPARE(m_ended, QStringList{asking});
    }

    void dialogBeforeItsContext()
    {
        m_watch->connected();
        m_busy = {u"later"_s};
        question(u"later"_s);
        m_watch->beImpatient();
        for (int i = 0; i < ScriptWatch::messagesOfALoop; ++i)
            m_watch->questionRefused();
        QCOMPARE(m_ended, QStringList());
        attach(u"later"_s);
        QCOMPARE(m_ended, QStringList{u"later"_s});
    }

    void contextReplacement()
    {
        m_watch->connected();
        m_busy = {QString()};
        question();
        QVERIFY(m_watch->isPageBusy());
        QVERIFY(!m_watch->receive(event(u"Runtime.executionContextsCleared"_s, {})));
        QVERIFY(!m_watch->isPageBusy());
        m_watch->endScripts();
        QCOMPARE(m_ended, QStringList());
        ownFrame({});
        question();
        m_watch->endScripts();
        QCOMPARE(m_ended, QStringList{QString()});
    }

    void beforeUnloadIsNotAScriptDialog()
    {
        m_watch->connected();
        m_busy = {QString()};
        const int before = m_requests;
        QVERIFY(m_watch->receive(
                event(u"Page.javascriptDialogOpening"_s,
                      {{u"frameId"_s, u"frame/"_s}, {u"type"_s, u"beforeunload"_s}})));
        m_watch->endScripts();
        QCOMPARE(m_requests, before);
        QCOMPARE(m_ended, QStringList());
    }

    void unknownCallerCannotReuseTheLastOne()
    {
        m_watch->connected();
        m_busy = {QString()};
        question();
        rest({});
        m_busy = {QString()};
        const int before = m_requests;
        QVERIFY(m_watch->receive(
                event(u"Page.javascriptDialogOpening"_s, {{u"type"_s, u"alert"_s}})));
        m_watch->beImpatient();
        for (int i = 0; i < ScriptWatch::messagesOfALoop; ++i)
            m_watch->questionRefused();
        m_watch->endScripts();
        QCOMPARE(m_requests, before);
        QCOMPARE(m_ended, QStringList());
    }

    void messagesOfOthers()
    {
        const QList<QByteArray> messages{"{\"id\":1,\"result\":{}}",
                                         "{\"id\":1900000001,\"result\":{}}",
                                         "{\"id\":",
                                         event(u"DOM.documentUpdated"_s, {}),
                                         "",
                                         "null"};
        for (const QByteArray &json : messages)
            QVERIFY2(!m_watch->receive(json), json);
    }
};

QTEST_GUILESS_MAIN(TestScriptWatch)
#include "tst_scriptwatch.moc"
