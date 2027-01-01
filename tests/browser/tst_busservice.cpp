// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// On a bus of its own; see CMakeLists.txt.

#include "busservice.h"

#include "computersettings.h"
#include "onlyprogram.h"
#include "profileicons.h"
#include "profilepicture.h"
#include "profileregistry.h"
#include "roundedpicture.h"
#include "../removeprofile.h"
#include "startwakaba.h"
#include "untiltheend.h"

#include <QBuffer>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusReply>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <chrono>
#include <csignal>
#include <memory>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

const QString name = u"app.atmosphera.Wakaba"_s;
const QString path = u"/app/atmosphera/Wakaba"_s;
const QString interfaceName = u"app.atmosphera.Wakaba1"_s;

QByteArray pngOf(const QColor &color)
{
    QImage image(300, 300, QImage::Format_RGB32);
    image.fill(color);
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return png;
}

} // namespace

class TestBusService : public QObject
{
    Q_OBJECT

private:
    struct Asked
    {
        StartRequest request;
        BusService::Answered answered;
    };

    std::unique_ptr<QTemporaryDir> m_folder;
    std::unique_ptr<ProfileRegistry> m_registry;
    std::unique_ptr<ComputerSettings> m_computer;
    std::unique_ptr<PlaceList> m_places;
    QList<Asked> m_asked;
    QUuid m_volcano;

    QUuid add(const QString &handle, const std::optional<ProfilePicture> &picture = {})
    {
        const auto id = m_registry->prepareNew();
        if (!id || !QDir().mkpath(m_registry->folderOf(*id))
            || m_registry->add(*id, handle, picture) != RegistryResult::Done)
            return {};
        return *id;
    }
    std::unique_ptr<BusService> service(BusService::Role role = BusService::Role::Browser,
                                        const QDBusConnection &bus = QDBusConnection::sessionBus())
    {
        return std::make_unique<BusService>(
                *m_places,
                [this](const StartRequest &request, const BusService::Answered &answered) {
                    m_asked.append({request, answered});
                },
                role, bus);
    }
    std::unique_ptr<BusService> runningService()
    {
        auto running = service();
        // Without it the tests fail, and say more.
        (void)QTest::qWaitFor([&] { return running->hasName(); });
        return running;
    }
    // Another program: with a connection of its own, or the bus isn't asked at all.
    static QDBusConnection other(const QString &connection = u"other"_s)
    {
        return QDBusConnection::connectToBus(QDBusConnection::SessionBus, connection);
    }
    static QDBusMessage call(const QString &method, const QVariantList &arguments = {},
                             const QString &from = u"other"_s)
    {
        QDBusMessage message = QDBusMessage::createMethodCall(name, path, interfaceName, method);
        message.setArguments(arguments);
        QDBusPendingCallWatcher watcher(other(from).asyncCall(message, 20000));
        QSignalSpy finished(&watcher, &QDBusPendingCallWatcher::finished);
        if (!watcher.isFinished())
            finished.wait(25000);
        return watcher.reply();
    }
    // They are on the bus when this returns, but nobody here has looked yet.
    static QList<QDBusPendingCall> callsThatNobodyHasSeen(int count)
    {
        QDBusMessage message = QDBusMessage::createMethodCall(name, path, interfaceName, u"Open"_s);
        message.setArguments({u"guest"_s, u"https://a.example"_s, QVariantMap()});
        QList<QDBusPendingCall> calls;
        for (int i = 0; i < count; ++i)
            calls << other().asyncCall(message);
        (void)other().call(QDBusMessage::createMethodCall(u"org.freedesktop.DBus"_s,
                                                          u"/org/freedesktop/DBus"_s,
                                                          u"org.freedesktop.DBus"_s, u"GetId"_s));
        return calls;
    }
    static QList<QStringList> listed()
    {
        QList<QStringList> places;
        const QDBusMessage reply = call(u"ListPlaces"_s);
        if (reply.type() != QDBusMessage::ReplyMessage || reply.signature() != u"a(sss)")
            return {{reply.errorMessage(), reply.signature()}};
        const auto argument = reply.arguments().first().value<QDBusArgument>();
        argument.beginArray();
        while (!argument.atEnd()) {
            QString id, kind, shown;
            argument.beginStructure();
            argument >> id >> kind >> shown;
            argument.endStructure();
            places << QStringList{id, kind, shown};
        }
        argument.endArray();
        return places;
    }

    int m_heard = 0;

public slots:
    void hear() { ++m_heard; }

private slots:
    void init()
    {
        // One of these tests stops the bus for a moment, which no desktop could stand.
        if (!qEnvironmentVariableIsSet("WAKABA_TEST_OWN_BUS"))
            QSKIP("Needs a session bus of its own; see CMakeLists.txt");
        QVERIFY(QDBusConnection::sessionBus().isConnected());
        m_folder = std::make_unique<QTemporaryDir>();
        QVERIFY(m_folder->isValid());
        m_registry = std::make_unique<ProfileRegistry>(m_folder->path());
        m_computer = std::make_unique<ComputerSettings>(m_folder->path());
        m_volcano = add(u"Volcano"_s);
        QVERIFY(!m_volcano.isNull());
        m_places = std::make_unique<PlaceList>(*m_registry, *m_computer);
        m_asked.clear();
    }

    void inTheOrderOfTheBar()
    {
        const auto running = runningService();
        QVERIFY(running->hasName());
        const QUuid school = add(u"School"_s);
        QCOMPARE(listed(),
                 (QList<QStringList>{
                         {u"none"_s, u"none"_s, u"No profile"_s},
                         {u"guest"_s, u"guest"_s, u"Guest"_s},
                         {idOf({EntryKind::Profile, m_volcano}), u"profile"_s, u"Volcano"_s},
                         {idOf({EntryKind::Profile, school}), u"profile"_s, u"School"_s}}));
    }

    void changesAreTold()
    {
        const auto running = runningService();
        int told = 0;
        const QObject context;
        connect(m_places.get(), &PlaceList::changed, &context, [&] { ++told; });
        const auto before = listed();
        QCOMPARE(m_registry->setHandle(m_volcano, u"Krakatoa"_s), RegistryResult::Done);
        QCOMPARE(told, 1);
        auto after = listed();
        QCOMPARE(after.at(2).at(2), u"Krakatoa"_s);
        // Its id is still the same.
        after[2][2] = u"Volcano"_s;
        QCOMPARE(after, before);
        QCOMPARE(m_registry->setPicture(m_volcano, ProfilePicture::icon(u"rocket"_s)),
                 RegistryResult::Done);
        QCOMPARE(told, 2);
        m_computer->pickGuestIcon(u"rocket"_s);
        QCOMPARE(told, 3);
        // Not of the list: that is nobody's business.
        m_computer->setShowSource(false);
        m_computer->pickGuestColor(u"mint"_s);
        QCOMPARE(m_registry->setColor(m_volcano, u"rose"_s), RegistryResult::Done);
        QCOMPARE(told, 3);
        QCOMPARE(removeProfile(*m_registry, m_volcano), RegistryResult::Done);
        QCOMPARE(told, 4);
        QCOMPARE(listed().size(), 2);
    }

    void signalReachesOthers()
    {
        const auto running = runningService();
        m_heard = 0;
        QVERIFY(other().connect(name, path, interfaceName, u"PlacesChanged"_s, this, SLOT(hear())));
        QVERIFY(!add(u"School"_s).isNull());
        QTRY_COMPARE(m_heard, 1);
    }

    void pictures()
    {
        QTemporaryDir files;
        QFile file(files.filePath(u"red.png"_s));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(pngOf(Qt::red));
        file.close();
        PictureProblem problem = PictureProblem::None;
        const auto own = ProfilePicture::fromFile(file.fileName(), &problem);
        QVERIFY(own);
        const QUuid red = add(u"Red"_s, own);
        const auto running = runningService();
        const auto picture = [](const QString &id, int size) {
            return QImage::fromData(
                    call(u"Picture"_s, {id, size}).arguments().value(0).toByteArray(), "PNG");
        };
        for (const QString &id : {u"none"_s, u"guest"_s, idOf({EntryKind::Profile, m_volcano})}) {
            QCOMPARE(picture(id, 48).size(), QSize(48, 48));
            QCOMPARE(picture(id, 5000).size(), QSize(256, 256));
        }
        const ProfileIcons icons;
        for (const auto &[id, icon] :
             {std::pair(u"none"_s, u"no-profile"_s), {u"guest"_s, u"guest"_s}})
            QCOMPARE(picture(id, 64),
                     loadPicture(icons.picture(icon, 64), {64, 64})
                             .convertToFormat(QImage::Format_ARGB32));
        QVERIFY(picture(u"none"_s, 64) != picture(u"guest"_s, 64));
        const QImage shown = picture(idOf({EntryKind::Profile, red}), 32);
        QCOMPARE(shown.size(), QSize(32, 32));
        QCOMPARE(shown.pixelColor(16, 16), QColor(Qt::red));

        QCOMPARE(call(u"Picture"_s, {u"gone"_s, 32}).errorName(),
                 u"app.atmosphera.Wakaba1.Error.UnknownPlace"_s);
        QCOMPARE(call(u"Picture"_s, {u"none"_s, 0}).errorName(),
                 u"org.freedesktop.DBus.Error.InvalidArgs"_s);
    }

    void opening()
    {
        const auto running = runningService();
        const QString id = idOf({EntryKind::Profile, m_volcano});
        const QString address = u"https://m\u00fcller.example/?a=1&b=%20"_s;
        const QDBusMessage message = [&] {
            QDBusMessage message =
                    QDBusMessage::createMethodCall(name, path, interfaceName, u"Open"_s);
            message.setArguments({id, address,
                                  QVariantMap{{u"activation-token"_s, u"token"_s},
                                              {u"new-window"_s, true},
                                              {u"something-later"_s, 5}}});
            return message;
        }();
        QDBusPendingCallWatcher reply(other().asyncCall(message));
        QTRY_COMPARE(m_asked.size(), 1);
        const StartRequest request = m_asked.first().request;
        QCOMPARE(request.text, address);
        QCOMPARE(request.place, id);
        QCOMPARE(request.activation, "token");
        QVERIFY(request.newWindow && !request.notAnAddress && request.started > 0);
        // It is answered when it is done.
        QTest::qWait(100);
        QVERIFY(!reply.isFinished());
        m_asked.first().answered(Answer::Done);
        QTRY_VERIFY(reply.isFinished());
        QVERIFY(!reply.isError());
    }

    void openingFails_data()
    {
        QTest::addColumn<QString>("id");
        QTest::addColumn<QString>("address");
        QTest::addColumn<QVariantMap>("options");
        QTest::addColumn<std::optional<Answer>>("answer");
        QTest::addColumn<QString>("error");
        const QString own = u"app.atmosphera.Wakaba1.Error."_s;
        QTest::newRow("unknown place")
                << idToTextOfNobody() << u"https://a.example"_s << QVariantMap()
                << std::optional<Answer>() << own + u"UnknownPlace"_s;
        QTest::newRow("a name is no id") << u"Volcano"_s << u"https://a.example"_s << QVariantMap()
                                         << std::optional<Answer>() << own + u"UnknownPlace"_s;
        QTest::newRow("gone meanwhile")
                << u"guest"_s << u"https://a.example"_s << QVariantMap()
                << std::optional<Answer>(Answer::UnknownPlace) << own + u"UnknownPlace"_s;
        QTest::newRow("can't start") << u"guest"_s << u"https://a.example"_s << QVariantMap()
                                     << std::optional<Answer>() << own + u"CannotStart"_s;
        QTest::newRow("too long") << u"guest"_s << QString(200000, u'a') << QVariantMap()
                                  << std::optional<Answer>()
                                  << u"org.freedesktop.DBus.Error.InvalidArgs"_s;
        QTest::newRow("token too long")
                << u"guest"_s << u"https://a.example"_s
                << QVariantMap{{u"activation-token"_s, QString(1025, u'a')}}
                << std::optional<Answer>() << u"org.freedesktop.DBus.Error.InvalidArgs"_s;
    }

    void openingFails()
    {
        QFETCH(QString, id);
        QFETCH(QString, address);
        QFETCH(QVariantMap, options);
        QFETCH(std::optional<Answer>, answer);
        BusService running(
                *m_places,
                [&](const StartRequest &, const BusService::Answered &answered) {
                    answered(answer);
                },
                BusService::Role::Browser);
        QTRY_VERIFY(running.hasName());
        const QDBusMessage reply = call(u"Open"_s, {id, address, options});
        QTEST(reply.errorName(), "error");
        // What somebody wanted to open is in no message.
        QVERIFY(!reply.errorMessage().contains(u"a.example"));
    }

    void startWithABusThatIsBusy()
    {
        const uint bus =
                QDBusConnection::sessionBus().interface()->servicePid(u"org.freedesktop.DBus"_s);
        QVERIFY(bus > 0);
        const auto isStopped = [bus] {
            QFile file(u"/proc/%1/stat"_s.arg(bus));
            return file.open(QIODevice::ReadOnly) && file.readAll().contains(") T ");
        };
        // It goes on in any case, so that a start that waits for it ends as well.
        QProcess later;
        later.start(u"/bin/sh"_s, {u"-c"_s, u"sleep 5; kill -CONT %1"_s.arg(bus)});
        QVERIFY(later.waitForStarted());
        QCOMPARE(kill(pid_t(bus), SIGSTOP), 0);
        QTRY_VERIFY(isStopped());
        const auto starting = service();
        const bool didNotWait = isStopped();
        kill(pid_t(bus), SIGCONT);
        QVERIFY(didNotWait);
        QVERIFY(!starting->hasName());
        QTRY_VERIFY(starting->hasName());
        later.kill();
        later.waitForFinished();
    }

    void standInGivesWay()
    {
        auto standIn = service(BusService::Role::StandIn, other(u"stand-in"_s));
        QVERIFY(standIn->hasName());
        QSignalSpy replaced(standIn.get(), &BusService::replaced);
        // A second one is not needed.
        const auto another = service(BusService::Role::StandIn, other(u"another"_s));
        QVERIFY(!another->hasName());
        const auto browser = service(BusService::Role::Browser, other(u"browser"_s));
        QTRY_VERIFY(browser->hasName());
        QTRY_COMPARE(replaced.size(), 1);
        QVERIFY(!standIn->hasName());
        // One on another screen waits for its turn.
        const auto second = service(BusService::Role::Browser, other(u"second"_s));
        QVERIFY(!QTest::qWaitFor([&] { return second->hasName(); }, 300));
        browser->leave();
        QTRY_VERIFY(second->hasName());
        standIn.reset();
        QCOMPARE(listed().size(), 3);
    }

    // A program that is started for a request; see startedForTheTest().
    void handedRequest_data()
    {
        QTest::addColumn<QString>("does");
        QTest::addColumn<std::optional<Answer>>("answer");
        QTest::addColumn<bool>("takes");
        QTest::newRow("opens it") << u"open"_s << std::optional(Answer::Done) << true;
        QTest::newRow("has no such place")
                << u"refuse"_s << std::optional(Answer::UnknownPlace) << true;
        QTest::newRow("ends before it opens") << u"end"_s << std::optional<Answer>() << true;
        QTest::newRow("ends at once") << u"end at once"_s << std::optional<Answer>() << false;
    }

    void handedRequest()
    {
        QFETCH(QString, does);
        QFETCH(bool, takes);
        const StartRequest request{.text = QString(StartRequest::longestText, u'a'),
                                   .activation = "a-token",
                                   .started = 5,
                                   .place = u"guest"_s,
                                   .newWindow = true};
        WakabaStart start(request, environmentFor(does));
        QSignalSpy answered(&start, &WakabaStart::answered);
        QTRY_COMPARE_WITH_TIMEOUT(answered.size(), 1, 20000);
        QTEST(answered.first().first().value<std::optional<Answer>>(), "answer");
        QCOMPARE(taken(), takes ? packed(request) : QByteArray());
        QCOMPARE(answered.size(), 1);
    }

    void handedByAProgramThatEnds()
    {
        const StartRequest request{.text = u"https://a.example"_s};
        QVERIFY(WakabaStart(request, environmentFor(u"open"_s)).waitUntilTaken());
        QTRY_COMPARE(taken(), packed(request));
        QVERIFY(!WakabaStart(request, environmentFor(u"end at once"_s)).waitUntilTaken());
    }

    // Whoever asked has been told that nothing was opened. That has to stay true.
    void takenTooLate()
    {
        const StartRequest request{.text = u"https://a.example"_s};
        QVERIFY(!WakabaStart(request, environmentFor(u"wait and open"_s)).waitUntilTaken());
        QTRY_COMPARE_WITH_TIMEOUT(taken(), "nothing", 20000);
    }

    void noStartWithoutAScreen()
    {
        QProcessEnvironment environment = environmentFor(u"open"_s);
        environment.remove(u"WAYLAND_DISPLAY"_s);
        environment.remove(u"DISPLAY"_s);
        WakabaStart start({.text = u"https://a.example"_s}, environment);
        QSignalSpy answered(&start, &WakabaStart::answered);
        QTRY_COMPARE(answered.size(), 1);
        QCOMPARE(answered.first().first().value<std::optional<Answer>>(), std::nullopt);
        QCOMPARE(taken(), QByteArray());
    }

    // What arrives at the last moment would end with this program if it still opened it.
    void callsAtTheEndGoToTheNext()
    {
        OnlyProgram program(m_folder->path(), u"program"_s);
        QVERIFY(program.claim());
        int opened = 0;
        program.serve([&](const StartRequest &) {
            ++opened;
            return Answer::Done;
        });
        QList<std::optional<Answer>> answers;
        BusService running(
                *m_places,
                [&](const StartRequest &request, const BusService::Answered &answered) {
                    program.ask(request, [&, answered](std::optional<Answer> answer) {
                        answers << answer;
                        answered(Answer::Done);
                    });
                },
                BusService::Role::Browser);
        QTRY_VERIFY(running.hasName());
        QList<QDBusPendingCall> calls = callsThatNobodyHasSeen(3);
        QCOMPARE(answers.size(), 0);
        leaveToTheNext(program, running);
        QCOMPARE(opened, 0);
        QCOMPARE(answers, (QList<std::optional<Answer>>(3, std::nullopt)));
        for (QDBusPendingCall &pending : calls) {
            QTRY_VERIFY(pending.isFinished());
            QVERIFY(!pending.isError());
        }
    }

    void callsBeforeLeavingAreAnswered()
    {
        auto running = runningService();
        QList<QDBusPendingCall> calls = callsThatNobodyHasSeen(10);
        QCOMPARE(m_asked.size(), 0);
        running->leave();
        QCOMPARE(m_asked.size(), 10);
        for (const Asked &asked : std::as_const(m_asked))
            asked.answered(Answer::Done);
        for (QDBusPendingCall &pending : calls) {
            QTRY_VERIFY(pending.isFinished());
            QVERIFY(!pending.isError());
        }
    }

private:
    QProcessEnvironment environmentFor(const QString &does) const
    {
        QFile::remove(m_folder->filePath(u"taken"_s));
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert(u"WAYLAND_DISPLAY"_s, u"wayland-1"_s);
        environment.insert(u"WAKABA_TEST_DOES"_s, does);
        environment.insert(u"WAKABA_TEST_FILE"_s, m_folder->filePath(u"taken"_s));
        return environment;
    }
    QByteArray taken() const
    {
        QFile file(m_folder->filePath(u"taken"_s));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    static QString idToTextOfNobody() { return idOf({EntryKind::Profile, QUuid::createUuid()}); }
};

// What the test starts instead of Wakaba: notes what it was given.
int startedForTheTest()
{
    const QString does = qEnvironmentVariable("WAKABA_TEST_DOES");
    if (does == u"end at once")
        return 0;
    if (does == u"wait and open")
        QThread::sleep(std::chrono::seconds(12));
    HandedRequest handed;
    const auto request = handed.take();
    const QString path = qEnvironmentVariable("WAKABA_TEST_FILE");
    QFile file(path + u".new"_s);
    if (!file.open(QIODevice::WriteOnly))
        return 1;
    file.write(request ? packed(*request) : QByteArray("nothing"));
    file.close();
    file.rename(path);
    if (request && does != u"end")
        handed.answer(does == u"refuse" ? Answer::UnknownPlace : Answer::Done);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 2 && qstrcmp(argv[1], handedRequestOption) == 0)
        return startedForTheTest();
    QGuiApplication app(argc, argv);
    TestBusService test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_busservice.moc"
