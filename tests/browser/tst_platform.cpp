// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "platform.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>
#include <csignal>
#include <cstdlib>
#include <memory>
#include <thread>

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <xcb/xcb.h>

using namespace wakaba;

// An X server that greets whoever connects, or takes connections and never says anything.
class SmallXServer
{
public:
    SmallXServer(const QByteArray &path, bool greets) : m_socket(socket(AF_UNIX, SOCK_STREAM, 0))
    {
        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        qstrncpy(address.sun_path, path.constData(), sizeof address.sun_path);
        m_listens = bind(m_socket, reinterpret_cast<sockaddr *>(&address), sizeof address) == 0
                && listen(m_socket, 8) == 0;
        if (m_listens && greets)
            m_thread = std::thread([this] { greet(); });
    }

    ~SmallXServer()
    {
        // Ends accept() as well.
        shutdown(m_socket, SHUT_RDWR);
        if (m_thread.joinable())
            m_thread.join();
        close(m_socket);
    }

    bool listens() const { return m_listens; }

private:
    void greet()
    {
        for (int client; (client = accept(m_socket, nullptr, nullptr)) >= 0; close(client)) {
            char request[256];
            if (read(client, request, sizeof request) <= 0)
                continue;
            struct
            {
                xcb_setup_t setup;
                xcb_screen_t screen;
            } greeting{};
            greeting.setup.status = 1;
            greeting.setup.protocol_major_version = 11;
            greeting.setup.length = (sizeof greeting - 8) / 4;
            greeting.setup.roots_len = 1;
            if (write(client, &greeting, sizeof greeting) < 0)
                continue;
            while (read(client, request, sizeof request) > 0) { }
        }
    }

    int m_socket;
    bool m_listens = false;
    std::thread m_thread;
};

class TestPlatform : public QObject
{
    Q_OBJECT

private slots:
    void displayBackend_data()
    {
        QTest::addColumn<QString>("display");
        QTest::addColumn<QByteArray>("backend");

        // Of an earlier session, for example.
        QTest::newRow("X server that is gone") << QStringLiteral(":7777") << QByteArray("headless");
        QTest::newRow("empty") << QString() << QByteArray("headless");
    }

    void displayBackend()
    {
        QFETCH(QString, display);
        QProcessEnvironment environment;
        environment.insert(QStringLiteral("WAYLAND_DISPLAY"), QStringLiteral("wayland-1"));
        environment.insert(QStringLiteral("DISPLAY"), display);
        QTEST(platform::displayBackend(environment), "backend");
    }

    void displayBackendAndTheAnswer_data()
    {
        QTest::addColumn<bool>("greets");
        QTest::addColumn<QByteArray>("backend");
        QTest::newRow("greets") << true << QByteArray("x11");
        // Wakaba has to start without it.
        QTest::newRow("says nothing") << false << QByteArray("headless");
    }

    void displayBackendAndTheAnswer()
    {
        QFETCH(bool, greets);
        const QTemporaryDir folder;
        const QString path = folder.filePath(QStringLiteral("x"));
        const SmallXServer server(QFile::encodeName(path), greets);
        QVERIFY(server.listens());
        QProcessEnvironment environment;
        environment.insert(QStringLiteral("DISPLAY"), path);
        QTEST(platform::displayBackend(environment), "backend");
    }

    void askedToEnd_data()
    {
        QTest::addColumn<int>("signal");
        QTest::newRow("end of the session") << SIGTERM;
        QTest::newRow("terminal closed") << SIGHUP;
        QTest::newRow("Ctrl+C") << SIGINT;
    }

    void askedToEnd()
    {
        QFETCH(int, signal);
        int asked = 0;
        auto context = std::make_unique<QObject>();
        platform::whenAskedToEnd(context.get(), [&] { ++asked; });
        QVERIFY(!platform::isAskedToEnd());
        raise(signal);
        // Not from inside of the signal. But who asks knows it at once.
        QCOMPARE(asked, 0);
        QVERIFY(platform::isAskedToEnd());
        QTRY_COMPARE(asked, 1);
        // Whoever insists changes nothing, also when the program is ending already.
        raise(signal);
        QCoreApplication::processEvents();
        QCOMPARE(asked, 1);
        context.reset();
        raise(signal);
        QCoreApplication::processEvents();
        QCOMPARE(asked, 1);
    }

    void namesScreen_data()
    {
        QTest::addColumn<QStringList>("variables");
        QTest::addColumn<bool>("names");
        QTest::newRow("Wayland") << QStringList{QStringLiteral("WAYLAND_DISPLAY=wayland-1")}
                                 << true;
        QTest::newRow("X") << QStringList{QStringLiteral("DISPLAY=:0")} << true;
        QTest::newRow("neither") << QStringList{QStringLiteral("HOME=/home/kid")} << false;
        QTest::newRow("empty") << QStringList{QStringLiteral("WAYLAND_DISPLAY="),
                                              QStringLiteral("DISPLAY=")}
                               << false;
    }

    void namesScreen()
    {
        QFETCH(QStringList, variables);
        QProcessEnvironment environment;
        for (const QString &variable : std::as_const(variables))
            environment.insert(variable.section(u'=', 0, 0), variable.section(u'=', 1));
        QTEST(platform::namesScreen(environment), "names");
    }

    void displayBackendWithAnXServer()
    {
        const auto environment = QProcessEnvironment::systemEnvironment();
        xcb_connection_t *connection = xcb_connect(nullptr, nullptr);
        const bool answers = !xcb_connection_has_error(connection);
        xcb_disconnect(connection);
        if (!answers)
            QSKIP("There is no X server");
        QCOMPARE(platform::displayBackend(environment), "x11");
    }

    void leftoversOfTheStartingProgram()
    {
        qputenv("QT_WAYLAND_SHELL_INTEGRATION", "xdg-shell");
        platform::prepareProcess();
        QCOMPARE(qgetenv("QT_WAYLAND_SHELL_INTEGRATION"), "xdg-shell");
        qputenv("QT_WAYLAND_SHELL_INTEGRATION", "layer-shell");
        platform::prepareProcess();
        QVERIFY(!qEnvironmentVariableIsSet("QT_WAYLAND_SHELL_INTEGRATION"));
    }

    void displayBackendWithoutVariable()
    {
        QCOMPARE(platform::displayBackend(QProcessEnvironment()), "headless");
    }

    void startMoment()
    {
        const qint64 moment = platform::startMoment();
        QVERIFY(moment > 0);
        QCOMPARE(platform::startMoment(), moment);
        QVERIFY(platform::presentMoment() >= moment);
        QVERIFY(platform::presentMoment() < moment + 100000);
        // In hundredths of a second since the computer was turned on, as everywhere in /proc.
        QFile file(QStringLiteral("/proc/uptime"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const double now = file.readAll().split(' ').first().toDouble();
        QVERIFY(double(moment) / double(sysconf(_SC_CLK_TCK)) <= now + 1);
    }

    void activation()
    {
        platform::setActivation("a-token_1");
        QCOMPARE(platform::activation(), "a-token_1");
        // It ends up in the environment.
        platform::setActivation("a token\n");
        QCOMPARE(platform::activation(), "");
        platform::setActivation("another");
        platform::setActivation({});
        QCOMPARE(platform::activation(), "");
    }

    void startArguments_data()
    {
        QTest::addColumn<QByteArrayList>("arguments");
        QTest::newRow("none") << QByteArrayList{};
        QTest::newRow("address") << QByteArrayList{"https://a.example"};
        QTest::newRow("empty") << QByteArrayList{""};
        QTest::newRow("empty between others") << QByteArrayList{"--place", "", "a"};
        // No argument can be longer.
        QTest::newRow("longest") << QByteArrayList{QByteArray(128 * 1024 - 1, 'a')};
    }

    void startArguments()
    {
        QFETCH(QByteArrayList, arguments);
        // One after the other, as the system puts them, and the environment right behind.
        const QByteArray name("wakaba", 7);
        const QByteArray behind("HOME=/home/kid", 15);
        QByteArray memory = name;
        for (const QByteArray &argument : std::as_const(arguments))
            memory += argument + '\0';
        const qsizetype length = memory.size() - name.size();
        memory += behind;
        std::vector<char *> argv{memory.data()};
        char *next = memory.data() + name.size();
        for (const QByteArray &argument : std::as_const(arguments)) {
            argv.push_back(next);
            next += argument.size() + 1;
        }
        argv.push_back(nullptr);

        platform::StartArguments taken(int(argv.size()) - 1, argv.data());
        QCOMPARE(memory, name + QByteArray(length, '\0') + behind);
        // The copies are the same.
        QCOMPARE(taken.count(), arguments.size() + 1);
        QCOMPARE(taken.list()[0], "wakaba");
        QVERIFY(!taken.list()[taken.count()]);
        for (qsizetype i = 0; i < arguments.size(); ++i)
            QCOMPARE(QByteArray(taken.list()[i + 1]), arguments.at(i));

        // As Qt does with its own options.
        char *first = taken.list()[1];
        if (taken.count() > 2) {
            std::copy(taken.list() + 2, taken.list() + taken.count() + 1, taken.list() + 1);
            --taken.count();
        }
        taken.wipe();
        QCOMPARE(taken.count(), 1);
        QCOMPARE(taken.list()[0], "wakaba");
        QVERIFY(!taken.list()[1]);
        if (first)
            QCOMPARE(QByteArray(first, length), QByteArray(length, '\0'));
    }

    void activationAtTheStart()
    {
        for (const char *variable : {"XDG_ACTIVATION_TOKEN", "DESKTOP_STARTUP_ID"}) {
            qputenv(variable, "a-token");
            const char *given = std::getenv(variable);
            platform::StartArguments taken(0, nullptr);
            QCOMPARE(QByteArray(given, 7), QByteArray(7, '\0'));
            // Qt still finds it, and nobody who is started now.
            QCOMPARE(qgetenv(variable), "a-token");
            QVERIFY(!platform::environmentForOthers().contains(QLatin1StringView(variable)));
            const char *copy = std::getenv(variable);
            taken.wipe();
            QVERIFY(!qEnvironmentVariableIsSet(variable));
            QCOMPARE(QByteArray(copy, 7), QByteArray(7, '\0'));
        }
    }

    void desktopName()
    {
        const auto named = [](const QString &platform, const QString &wayland, const QString &x) {
            QProcessEnvironment environment;
            environment.insert(QStringLiteral("XDG_RUNTIME_DIR"), QStringLiteral("/run/user/7"));
            if (!wayland.isEmpty())
                environment.insert(QStringLiteral("WAYLAND_DISPLAY"), wayland);
            environment.insert(QStringLiteral("DISPLAY"), x);
            return platform::desktopName(environment, platform);
        };
        const QString wayland = QStringLiteral("wayland");
        const QString one = QStringLiteral("wayland-1");
        const QString x = QStringLiteral("xcb");
        const QString name = named(wayland, one, QStringLiteral(":0"));
        QCOMPARE(name.size(), 16);
        // The same screen, however it is named, and whatever X server is there beside it.
        QCOMPARE(named(wayland, QStringLiteral("/run/user/7/wayland-1"), {}), name);
        QVERIFY(named(wayland, QStringLiteral("wayland-2"), QStringLiteral(":0")) != name);
        QCOMPARE(named(wayland, {}, {}), named(wayland, QStringLiteral("wayland-0"), {}));
        QCOMPARE(named(x, one, QStringLiteral(":1")), named(x, {}, QStringLiteral(":1.0")));
        QVERIFY(named(x, {}, QStringLiteral(":1")) != named(x, {}, QStringLiteral(":10")));
        QVERIFY(named(x, one, QStringLiteral(":0")) != name);
        const QString far = QStringLiteral("127.0.0.1:0");
        QCOMPARE(named(x, {}, far + QStringLiteral(".1")), named(x, {}, far));
        QVERIFY(named(x, {}, QStringLiteral("127.0.0.1:1")) != named(x, {}, far));
        QVERIFY(named(x, {}, QStringLiteral("127.0.0.2:0")) != named(x, {}, far));
    }

    void keyPlaces_data()
    {
        QTest::addColumn<quint32>("scanCode");
        QTest::addColumn<int>("code");

        QTest::newRow("1") << 10u << int('1');
        QTest::newRow("0") << 19u << int('0');
        QTest::newRow("Q") << 24u << int('Q');
        QTest::newRow("A") << 38u << int('A');
        QTest::newRow("M") << 58u << int('M');
        QTest::newRow("semicolon") << 47u << 0xba;
        QTest::newRow("slash") << 61u << 0xbf;
        QTest::newRow("key next to left Shift") << 94u << 0xe2;
    }

    void keyPlaces()
    {
        QFETCH(quint32, scanCode);
        const auto code = platform::windowsKeyCodeAt(scanCode);
        QVERIFY(code);
        QTEST(*code, "code");
    }

    void otherKeysHaveNoPlace()
    {
        for (const quint32 scanCode : {0u, 9u, 22u, 23u, 36u, 50u, 65u, 1000u})
            QVERIFY(!platform::windowsKeyCodeAt(scanCode));
    }

    void keySides()
    {
        using platform::KeySide;
        for (const quint32 scanCode : {37u, 50u, 64u, 133u})
            QCOMPARE(platform::keySide(scanCode), KeySide::Left);
        for (const quint32 scanCode : {62u, 105u, 108u, 134u})
            QCOMPARE(platform::keySide(scanCode), KeySide::Right);
        for (const quint32 scanCode : {0u, 38u})
            QCOMPARE(platform::keySide(scanCode), KeySide::None);
    }
};

QTEST_GUILESS_MAIN(TestPlatform)
#include "tst_platform.moc"
