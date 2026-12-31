// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "onlyprogram.h"

#include <QBuffer>
#include <QDir>
#include <QFileInfo>
#include <QLockFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using namespace wakaba;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace {

const QString name = u"screen"_s;

// One start of the program, up to where it knows what to do.
struct Start
{
    Start(const QString &folder, const StartRequest &request,
          std::chrono::milliseconds patience = 1min)
        : program(folder, name), handing(program, request, patience)
    {
    }

    OnlyProgram program;
    HandingOver handing;
    QSignalSpy taken{&handing, &HandingOver::taken};
    QSignalSpy ownTurn{&handing, &HandingOver::ownTurn};
    QSignalSpy unanswered{&handing, &HandingOver::unanswered};
};

} // namespace

class TestOnlyProgram : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<QTemporaryDir> m_folder;
    QList<StartRequest> m_opened;

    OnlyProgram::Open opens()
    {
        return [this](const StartRequest &request) {
            m_opened.append(request);
            return Answer::Done;
        };
    }

private slots:
    void init()
    {
        m_folder = std::make_unique<QTemporaryDir>();
        QVERIFY(m_folder->isValid());
        m_opened.clear();
    }

    void onlyOneOfASession()
    {
        OnlyProgram first(m_folder->path(), name);
        OnlyProgram second(m_folder->path(), name);
        OnlyProgram elsewhere(m_folder->path(), u"another screen"_s);
        QVERIFY(first.claim());
        QVERIFY(first.claim());
        QVERIFY(!second.claim());
        QVERIFY(elsewhere.claim());
    }

    void withoutAFolderEachIsOnItsOwn()
    {
        OnlyProgram first({}, name);
        OnlyProgram second({}, name);
        QVERIFY(first.claim());
        QVERIFY(second.claim());
        const QString missing = m_folder->filePath(u"missing"_s);
        OnlyProgram third(missing, name);
        QVERIFY(third.claim());
    }

    void requestsArriveAsTheyWere_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QByteArray>("activation");

        QTest::newRow("new window") << QString() << QByteArray();
        QTest::newRow("address") << u"https://example.org/?a=1&b=2#part"_s << QByteArray("token");
        QTest::newRow("umlauts") << u"https://m\u00fcller.example/gr\u00f6\u00dfe%20?\u00fc"_s
                                 << QByteArray();
        QTest::newRow("as long as it can be")
                << QString(StartRequest::longestText, u'a') << QByteArray("token");
    }

    void requestsArriveAsTheyWere()
    {
        QFETCH(QString, text);
        QFETCH(QByteArray, activation);
        const StartRequest request{text,           activation, 1234567890123,
                                   text.isEmpty(), u"guest"_s, true};
        OnlyProgram running(m_folder->path(), name);
        QVERIFY(running.claim());
        running.serve(opens());
        Start next(m_folder->path(), request);
        next.handing.start();
        QTRY_COMPARE(next.taken.size(), 1);
        QCOMPARE(m_opened, QList{request});
        QCOMPARE(next.ownTurn.size(), 0);
    }

    // From this process, in one line with those from others.
    void askedInAnotherWay()
    {
        OnlyProgram running(m_folder->path(), name);
        QVERIFY(running.claim());
        bool possible = false;
        running.serve([&](const StartRequest &request) {
            if (!possible)
                return Answer::Later;
            m_opened.append(request);
            return request.text == u"2" ? Answer::UnknownPlace : Answer::Done;
        });
        QList<std::optional<Answer>> answers;
        const auto note = [&](std::optional<Answer> answer) { answers << answer; };
        running.ask({.text = u"1"_s}, note);
        Start start(m_folder->path(), {.text = u"3"_s});
        running.ask({.text = u"2"_s}, note);
        start.handing.start();
        QTest::qWait(200);
        QVERIFY(answers.isEmpty());
        possible = true;
        running.goOn();
        QTRY_COMPARE(start.taken.size(), 1);
        QCOMPARE(answers, (QList<std::optional<Answer>>{Answer::Done, Answer::UnknownPlace}));
        QCOMPARE(m_opened.size(), 3);
        QCOMPARE(m_opened.last().text, u"3"_s);

        // Nothing is swallowed at the end.
        possible = false;
        running.ask({.text = u"4"_s}, note);
        QCOMPARE(answers.size(), 2);
        running.leave();
        running.ask({.text = u"5"_s}, note);
        QCOMPARE(answers.size(), 4);
        QVERIFY(!answers.at(2) && !answers.at(3));
        QCOMPARE(m_opened.size(), 3);
    }

    void unknownPlace()
    {
        OnlyProgram running(m_folder->path(), name);
        QVERIFY(running.claim());
        running.serve([](const StartRequest &request) {
            return request.place == u"gone" ? Answer::UnknownPlace : Answer::Done;
        });
        Start gone(m_folder->path(), {.text = u"1"_s, .place = u"gone"_s});
        QSignalSpy refused(&gone.handing, &HandingOver::refused);
        gone.handing.start();
        Start next(m_folder->path(), {.text = u"2"_s});
        next.handing.start();
        QTRY_COMPARE(refused.size(), 1);
        QTRY_COMPARE(next.taken.size(), 1);
        QCOMPARE(gone.taken.size() + gone.ownTurn.size(), 0);
    }

    void onlyWholeRequestsAreTaken()
    {
        const StartRequest request{u"https://example.org"_s, "token"};
        QByteArray message = packed(request);
        QBuffer part;
        part.setData(message.chopped(1));
        QVERIFY(part.open(QIODevice::ReadOnly));
        QVERIFY(!takeRequest(part));
        // The rest can still come.
        QCOMPARE(part.pos(), 0);

        QBuffer whole(&message);
        QVERIFY(whole.open(QIODevice::ReadOnly));
        QCOMPARE(takeRequest(whole), request);

        QByteArray tooLong = packed({QString(StartRequest::longestText + 1, u'a'), {}});
        QBuffer refused(&tooLong);
        QVERIFY(refused.open(QIODevice::ReadOnly));
        QVERIFY(!takeRequest(refused));

        QByteArray other("GET / HTTP/1.1\r\n\r\n");
        QBuffer foreign(&other);
        QVERIFY(foreign.open(QIODevice::ReadOnly));
        QVERIFY(!takeRequest(foreign));
    }

    // They may all come before the first one is ready.
    void inTheOrderInWhichTheyCame()
    {
        OnlyProgram running(m_folder->path(), name);
        QVERIFY(running.claim());
        std::vector<std::unique_ptr<Start>> starts;
        QList<StartRequest> wanted;
        for (int i = 0; i < 20; ++i) {
            wanted.append({QString::number(i), {}});
            starts.push_back(std::make_unique<Start>(m_folder->path(), wanted.last()));
            starts.back()->handing.start();
        }
        running.serve(opens());
        QTRY_COMPARE(m_opened.size(), 20);
        QCOMPARE(m_opened, wanted);
        for (const auto &start : starts)
            QTRY_COMPARE(start->taken.size(), 1);
    }

    void whatCannotBeNowWaits()
    {
        OnlyProgram running(m_folder->path(), name);
        QVERIFY(running.claim());
        bool possible = false;
        int asked = 0;
        running.serve([&](const StartRequest &request) {
            ++asked;
            if (possible)
                m_opened.append(request);
            return possible ? Answer::Done : Answer::Later;
        });
        Start first(m_folder->path(), {u"1"_s, {}}, 100ms);
        first.handing.start();
        QTRY_COMPARE(asked, 1);
        Start second(m_folder->path(), {u"2"_s, {}}, 100ms);
        second.handing.start();
        QTRY_COMPARE(asked, 2);
        // It isn't silent, it only has no time.
        QTest::qWait(300);
        QCOMPARE(first.unanswered.size() + second.unanswered.size(), 0);
        QCOMPARE(first.taken.size() + second.taken.size(), 0);

        possible = true;
        running.goOn();
        QTRY_COMPARE(first.taken.size() + second.taken.size(), 2);
        QCOMPARE(m_opened, (QList<StartRequest>{{u"1"_s, {}}, {u"2"_s, {}}}));
    }

    void theNextTakesThePlaceOfOneThatEnds()
    {
        auto running = std::make_unique<OnlyProgram>(m_folder->path(), name);
        QVERIFY(running->claim());
        running->serve([](const StartRequest &) { return Answer::Later; });
        Start waiting(m_folder->path(), {u"1"_s, {}});
        waiting.handing.start();
        QTest::qWait(200);
        running->leave();
        Start late(m_folder->path(), {u"2"_s, {}});
        late.handing.start();
        QTest::qWait(200);
        QCOMPARE(waiting.taken.size() + late.taken.size(), 0);
        QCOMPARE(waiting.ownTurn.size() + late.ownTurn.size(), 0);

        // Only now is it gone. One of them is next, and the other one goes to that.
        running.reset();
        QTRY_COMPARE(waiting.ownTurn.size() + late.ownTurn.size(), 1);
        Start &next = waiting.ownTurn.isEmpty() ? late : waiting;
        Start &other = waiting.ownTurn.isEmpty() ? waiting : late;
        next.program.serve(opens());
        QTRY_COMPARE(other.taken.size(), 1);
        QCOMPARE(m_opened.size(), 1);
        QCOMPARE(other.ownTurn.size(), 0);
    }

    // As when the kid stops waiting: the connection is still open then.
    void givingUpWhileConnected()
    {
        OnlyProgram running(m_folder->path(), name);
        QVERIFY(running.claim());
        int asked = 0;
        running.serve([&](const StartRequest &) {
            ++asked;
            return Answer::Later;
        });
        for (int i = 1; i <= 20; ++i) {
            auto start = std::make_unique<Start>(m_folder->path(), StartRequest{u"1"_s, {}});
            start->handing.start();
            QTRY_VERIFY(asked >= i);
            start.reset();
            QTest::qWait(5);
        }
        // Nobody is left in the way of the next one.
        running.serve(opens());
        Start next(m_folder->path(), {u"2"_s, {}});
        next.handing.start();
        QTRY_COMPARE(next.taken.size(), 1);
        QCOMPARE(m_opened, (QList<StartRequest>{{u"2"_s, {}}}));
    }

    void silenceIsNoticed()
    {
        auto stuck = std::make_unique<QLockFile>(m_folder->filePath(name + u".lock"_s));
        QVERIFY(stuck->tryLock(0));
        Start start(m_folder->path(), {u"1"_s, {}}, 100ms);
        start.handing.start();
        QTRY_VERIFY(!start.unanswered.isEmpty());
        QCOMPARE(start.ownTurn.size(), 0);
        stuck->unlock();
        QTRY_COMPARE(start.ownTurn.size(), 1);
    }

    // For example an older version that still runs after an update.
    void notBeingUnderstoodIsNoticed()
    {
        QLockFile lock(m_folder->filePath(name + u".lock"_s));
        QVERIFY(lock.tryLock(0));
        QLocalServer other;
        QVERIFY(other.listen(m_folder->filePath(name)));
        int calls = 0;
        connect(&other, &QLocalServer::newConnection, this, [&] {
            ++calls;
            QLocalSocket *caller = other.nextPendingConnection();
            QTimer::singleShot(50ms, caller, &QLocalSocket::abort);
        });
        Start start(m_folder->path(), {u"1"_s, {}}, 500ms);
        start.handing.start();
        QTRY_VERIFY(!start.unanswered.isEmpty());
        QVERIFY(calls > 1);
        QCOMPARE(start.taken.size() + start.ownTurn.size(), 0);
    }

    void aSilentCallerHoldsNobodyUpForLong()
    {
        OnlyProgram running(m_folder->path(), name);
        QVERIFY(running.claim());
        running.serve(opens());
        QLocalSocket silent;
        silent.connectToServer(running.address());
        QVERIFY(silent.waitForConnected());
        QLocalSocket foreign;
        foreign.connectToServer(running.address());
        QVERIFY(foreign.waitForConnected());
        foreign.write("GET / HTTP/1.1\r\n\r\n");
        Start start(m_folder->path(), {u"1"_s, {}});
        start.handing.start();
        QTRY_COMPARE_WITH_TIMEOUT(start.taken.size(), 1, 30000);
        QCOMPARE(m_opened, (QList<StartRequest>{{u"1"_s, {}}}));
    }

    void nothingIsWrittenDown()
    {
        OnlyProgram running(m_folder->path(), name);
        QVERIFY(running.claim());
        running.serve(opens());
        const QFileInfo socket(running.address());
        QVERIFY(!(socket.permissions()
                  & (QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther | QFile::WriteOther)));
        Start start(m_folder->path(), {u"https://volcano.example"_s, {}});
        start.handing.start();
        QTRY_COMPARE(start.taken.size(), 1);
        const auto entries =
                QDir(m_folder->path()).entryInfoList(QDir::Files | QDir::Hidden | QDir::System);
        QCOMPARE(entries.size(), 2);
        QFile lock(running.address() + u".lock"_s);
        QVERIFY(lock.open(QIODevice::ReadOnly));
        QVERIFY(!lock.readAll().contains("volcano"));
        running.leave();
        QVERIFY(!QFileInfo::exists(running.address()));
    }
};

QTEST_GUILESS_MAIN(TestOnlyProgram)
#include "tst_onlyprogram.moc"
