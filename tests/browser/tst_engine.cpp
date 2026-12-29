// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "contexts.h"
#include "engine.h"
#include "messagepump.h"
#include "platform.h"

#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QPointer>
#include <QSignalSpy>
#include <QTest>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QFile>
#include <QScopeGuard>

#include <glib-unix.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <memory>

using namespace wakaba;

namespace {

bool leadsToXServer(int fileDescriptor)
{
    sockaddr_un address{};
    socklen_t size = sizeof address;
    if (getpeername(fileDescriptor, reinterpret_cast<sockaddr *>(&address), &size) != 0
        || address.sun_family != AF_UNIX)
        return false;
    // Names that are not in the file system start with a zero byte.
    return QByteArray(address.sun_path, sizeof address.sun_path).contains("/.X11-unix/X");
}

} // namespace

class TestEngine : public QObject
{
    Q_OBJECT

public:
    TestEngine(int argc, char **argv) : m_argc(argc), m_argv(argv) { }

private:
    int m_argc;
    char **m_argv;

private slots:
    void stopWithoutStart()
    {
        Engine engine;
        engine.stop();
    }

    // Not earlier, and not in the middle of the user's own end.
    void contextEndsWithItsUser_data()
    {
        QTest::addColumn<bool>("guest");
        QTest::newRow("no profile") << false;
        QTest::newRow("guest") << true;
    }

    void contextEndsWithItsUser()
    {
        QFETCH(bool, guest);
        const auto deleteNow = [] {
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        };
        Engine engine;
        const QPointer<BrowsingContext> context =
                guest ? engine.createGuestContext() : engine.createNoProfileContext();
        const QPointer<BrowsingContext> another =
                guest ? engine.createGuestContext() : engine.createNoProfileContext();
        auto user = std::make_unique<QObject>();
        QObject anotherUser;
        context->endWith(user.get());
        another->endWith(&anotherUser);
        deleteNow();
        QVERIFY(context);
        connect(user.get(), &QObject::destroyed, this, [&] { QVERIFY(context); });
        user.reset();
        QVERIFY(context);
        deleteNow();
        QVERIFY(!context);
        QVERIFY(another);
    }

    // Through GLib, like the engine's own. Nobody asks for work, so there is no
    // timer that could have run it.
    void engineEventsStartWork()
    {
        int ends[2];
        QCOMPARE(pipe(ends), 0);
        bool handled = false;
        const guint source = g_unix_fd_add(
                ends[0], G_IO_IN,
                [](gint, GIOCondition, gpointer data) -> gboolean {
                    *static_cast<bool *>(data) = true;
                    return G_SOURCE_REMOVE;
                },
                &handled);
        QVERIFY(source);
        MessagePump pump(platform::handleEngineEvents);
        for (const int descriptor : platform::engineEventSources())
            pump.watch(descriptor);
        QTest::qWait(100);
        QVERIFY(!handled);
        QCOMPARE(write(ends[1], "x", 1), 1);
        QTRY_VERIFY(handled);
        close(ends[0]);
        close(ends[1]);
    }

    // Only possible once in a process.
    void startAndStop()
    {
        const QString cache = QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation))
                                      .filePath(QStringLiteral("downloads"));
        QVERIFY(QDir().mkpath(cache));
        QTemporaryDir abandoned(QDir(cache).filePath(QStringLiteral("wakaba-XXXXXX")));
        QTemporaryDir kept(QDir(cache).filePath(QStringLiteral("wakaba-XXXXXX")));
        QVERIFY(abandoned.isValid() && kept.isValid());
        const auto write = [](const QString &path, const QByteArray &bytes) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
        };
        for (const QString &folder : {abandoned.path(), kept.path()}) {
            QVERIFY(write(QDir(folder).filePath(QStringLiteral("lock")),
                          "4194304\nwakaba\n\n\n\n"));
            QVERIFY(write(QDir(folder).filePath(QStringLiteral(".download.part")), "complete"));
        }
        QVERIFY(write(kept.filePath(QStringLiteral(".kept")), {}));
        const QString usual = QDir::tempPath();
        Engine engine;
        const QPointer<BrowsingContext> guest = engine.createGuestContext();
        QVERIFY(!guest->isReady());
        QSignalSpy initialized(&engine, &Engine::initialized);
        std::vector<int> sources;
        connect(&engine, &Engine::initialized, this,
                [&] { sources = platform::engineEventSources(); });
        QVERIFY(engine.start(m_argc, m_argv));
        QVERIFY(!QFileInfo::exists(abandoned.path()));
        abandoned.setAutoRemove(false);
        QVERIFY(QFileInfo::exists(kept.filePath(QStringLiteral(".download.part"))));
        QTRY_COMPARE_WITH_TIMEOUT(initialized.size(), 1, 15000);
        QTRY_VERIFY_WITH_TIMEOUT(guest->isReady(), 15000);
        const QPointer<BrowsingContext> anotherGuest = engine.createGuestContext();
        QVERIFY(guest != anotherGuest);
        QTRY_VERIFY_WITH_TIMEOUT(anotherGuest->isReady(), 15000);
        if (!qEnvironmentVariableIsEmpty("DISPLAY"))
            QVERIFY(std::ranges::any_of(sources, leadsToXServer));
        // Nobody else can read what the engine puts on the disk for a while.
        const QString temporary = QDir::tempPath();
        QVERIFY(temporary != usual);
        QCOMPARE(QFile::permissions(temporary) & (QFile::ReadGroup | QFile::ReadOther), 0);
        engine.stop();
        QVERIFY(!guest);
        QVERIFY(!anotherGuest);
        engine.stop();
        QVERIFY(!QFileInfo::exists(temporary));
        QCOMPARE(QDir::tempPath(), usual);
    }
};

int main(int argc, char **argv)
{
    if (const auto exitCode = Engine::runHelperProcess(argc, argv))
        return *exitCode;
    platform::prepareProcess();
    QGuiApplication app(argc, argv);
    TestEngine test(argc, argv);
    return QTest::qExec(&test, argc, argv);
}

#include "tst_engine.moc"
