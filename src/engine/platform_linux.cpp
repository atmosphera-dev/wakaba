// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "platform.h"

#include "privatedirectory.h"
#include "xserver.h"

#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSocketNotifier>
#include <QXmlStreamReader>

#include <fcntl.h>
#include <glib.h>
#include <sys/resource.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <utility>

namespace wakaba::platform {

using namespace Qt::StringLiterals;

namespace {

QDBusMessage portalCall(const QString &path, const QString &interface, const QString &method)
{
    QDBusMessage call = QDBusMessage::createMethodCall(u"org.freedesktop.portal.Desktop"_s, path,
                                                       interface, method);
    // One that isn't running shows no dialog.
    call.setAutoStartService(false);
    return call;
}

// The name can be left over from an earlier session. The engine wouldn't start with that.
bool xServerAnswers(const QByteArray &display)
{
    return xserver::connectTo(display).connection != nullptr;
}

// X11 has a name of its own for it, and some desktops give both.
constexpr const char *activationNames[] = {"XDG_ACTIVATION_TOKEN", "DESKTOP_STARTUP_ID"};

constexpr int endSignals[] = {SIGTERM, SIGHUP, SIGINT};
int endPipe[2] = {-1, -1};
volatile std::sig_atomic_t endAsked = 0;

// Almost nothing is allowed in here.
void noteEnd(int)
{
    const int error = errno;
    endAsked = 1;
    [[maybe_unused]] const ssize_t written = write(endPipe[1], "", 1);
    errno = error;
}

} // namespace

QByteArray displayBackend(const QProcessEnvironment &environment)
{
    // Not "wayland": there the engine can't reach the system clipboard, because
    // it has no window of its own that could have the focus.
    const QByteArray display = environment.value(u"DISPLAY"_s).toLocal8Bit();
    return !display.isEmpty() && xServerAnswers(display) ? "x11" : "headless";
}

bool namesScreen(const QProcessEnvironment &environment)
{
    return !environment.value(u"WAYLAND_DISPLAY"_s).isEmpty()
            || !environment.value(u"DISPLAY"_s).isEmpty();
}

QString runtimeFolder()
{
    // Not every program that starts others hands this on.
    const QString usual = qEnvironmentVariable("XDG_RUNTIME_DIR", u"/run/user/%1"_s.arg(getuid()));
    return QFileInfo(usual).isDir() ? privateDirectory(QDir(usual).filePath(u"wakaba/running"_s))
                                    : QString();
}

QString desktopName(const QProcessEnvironment &environment, const QString &platform)
{
    QString screen;
    if (platform.startsWith("wayland"_L1)) {
        // Also given with its path, or not at all.
        const QString socket = environment.value(u"WAYLAND_DISPLAY"_s, u"wayland-0"_s);
        screen = QDir(environment.value(u"XDG_RUNTIME_DIR"_s)).filePath(socket);
    } else if (platform == "xcb"_L1) {
        // Without the number of the monitor: "host:0.1". The host can have dots, too.
        const QString display = environment.value(u"DISPLAY"_s);
        const qsizetype dot = display.indexOf(u'.', display.lastIndexOf(u':') + 1);
        screen = dot < 0 ? display : display.first(dot);
    }
    const QByteArray name = (platform + u' ' + screen).toUtf8();
    const auto hash = QCryptographicHash::hash(name, QCryptographicHash::Sha256);
    // The path of a socket can't be long.
    return QString::fromLatin1(hash.first(8).toHex());
}

qint64 startMoment()
{
    QFile file(u"/proc/self/stat"_s);
    if (!file.open(QIODevice::ReadOnly))
        return 0;
    // The name of the program comes second, in brackets, and can contain anything. The third
    // field is the first one after it, and the moment is the 22nd.
    const QByteArray line = file.readAll();
    return line.sliced(line.lastIndexOf(')') + 1).simplified().split(' ').value(19).toLongLong();
}

qint64 presentMoment()
{
    timespec now{};
    if (clock_gettime(CLOCK_BOOTTIME, &now) != 0)
        return 0;
    const qint64 ticks = sysconf(_SC_CLK_TCK);
    return qint64(now.tv_sec) * ticks + qint64(now.tv_nsec) * ticks / 1'000'000'000;
}

QByteArray activation()
{
    return qgetenv("XDG_ACTIVATION_TOKEN");
}

// This is where Qt looks for it.
void setActivation(const QByteArray &activation)
{
    const bool isToken = std::all_of(activation.begin(), activation.end(),
                                     [](char c) { return c > ' ' && c <= '~'; });
    if (activation.isEmpty() || !isToken)
        qunsetenv("XDG_ACTIVATION_TOKEN");
    else
        qputenv("XDG_ACTIVATION_TOKEN", activation);
}

QProcessEnvironment environmentForOthers()
{
    auto environment = QProcessEnvironment::systemEnvironment();
    for (const char *name : activationNames)
        environment.remove(QLatin1StringView(name));
    return environment;
}

StartArguments::StartArguments(int argc, char **argv)
{
    for (int i = 1; i < argc; ++i)
        m_copies.insert(m_copies.end(), argv[i], argv[i] + std::strlen(argv[i]) + 1);
    if (argc > 0)
        m_list.push_back(argv[0]);
    char *copy = m_copies.data();
    for (int i = 1; i < argc; ++i) {
        m_list.push_back(copy);
        copy += std::strlen(copy) + 1;
        explicit_bzero(argv[i], std::strlen(argv[i]));
        argv[i] = nullptr;
    }
    m_count = int(m_list.size());
    m_list.push_back(nullptr);

    for (const char *name : activationNames) {
        // Not qgetenv(): this is the place itself.
        char *given = std::getenv(name);
        if (!given)
            continue;
        // Qt looks for it in the environment. A new value lies elsewhere.
        QByteArray value(given);
        explicit_bzero(given, std::strlen(given));
        qputenv(name, value);
        explicit_bzero(value.data(), value.size());
    }
}

void StartArguments::wipe()
{
    if (!m_copies.empty())
        explicit_bzero(m_copies.data(), m_copies.size());
    if (m_count > 1) {
        m_count = 1;
        m_list[1] = nullptr;
    }
    for (const char *name : activationNames) {
        if (char *value = std::getenv(name))
            explicit_bzero(value, std::strlen(value));
        qunsetenv(name);
    }
}

void prepareProcess()
{
    // After a crash the system would keep the memory, with pages and passwords in it. The
    // engine's processes inherit this, and none can raise it again.
    const rlimit nothing{0, 0};
    setrlimit(RLIMIT_CORE, &nothing);
    qputenv("MESA_SHADER_CACHE_DISABLE", "true");
    qputenv("__GL_SHADER_DISK_CACHE", "0");
    // Only what was compiled when Wakaba was built. Otherwise Qt compiles parts of its own
    // at the start and keeps them in the user's folder.
    qputenv("QML_DISK_CACHE", "aot-bytecode,aot-native");
    // While Qt runs the loop, the engine's own source in GLib's main context
    // always says that it must not wait. Qt would use that context too and never
    // sleep. handleEngineEvents() does what Qt then no longer does.
    qputenv("QT_NO_GLIB", "1");
    // Otherwise a compositor may refuse what a page copies when the last key press
    // is too old, without a word. Qt then hides all later copies of others. Also
    // tells about these while no window of ours has the focus. Qt falls back to
    // the usual way where the compositor doesn't offer this one.
    qputenv("QT_WAYLAND_USE_DATA_CONTROL", "1");
    // Panels and pickers set this for themselves. A window that isn't one of them is never
    // shown with it.
    if (qgetenv("QT_WAYLAND_SHELL_INTEGRATION") == "layer-shell")
        qunsetenv("QT_WAYLAND_SHELL_INTEGRATION");
}

void whenAskedToEnd(QObject *context, const std::function<void()> &asked)
{
    if (endPipe[0] < 0 && pipe2(endPipe, O_CLOEXEC | O_NONBLOCK) != 0)
        return;
    // What was for an earlier context.
    char old[16];
    while (read(endPipe[0], old, sizeof(old)) > 0) { }
    endAsked = 0;
    auto *notifier = new QSocketNotifier(endPipe[0], QSocketNotifier::Read, context);
    QObject::connect(notifier, &QSocketNotifier::activated, context, [notifier, asked] {
        notifier->setEnabled(false);
        asked();
    });
    struct sigaction action{};
    action.sa_handler = noteEnd;
    action.sa_flags = SA_RESTART;
    for (const int signal : endSignals)
        sigaction(signal, &action, nullptr);
}

bool isAskedToEnd()
{
    return endAsked;
}

void leaveEndToProgram()
{
    for (const int signal : endSignals)
        std::signal(signal, SIG_IGN);
}

void setTemporaryFolder(const QString &path)
{
    qputenv("TMPDIR", QFile::encodeName(path));
}

void handleEngineEvents()
{
    // Limited, so that a flood of events can't hold up the window.
    for (int i = 0; i < 20 && g_main_context_iteration(nullptr, FALSE); ++i) { }
}

std::vector<int> engineEventSources()
{
    GMainContext *context = g_main_context_default();
    if (!g_main_context_acquire(context))
        return {};
    // GLib only knows them between these two steps of a round.
    gint priority = 0;
    g_main_context_prepare(context, &priority);
    std::vector<GPollFD> entries;
    gint count = 0;
    do {
        entries.resize(size_t(count));
        gint timeout = 0;
        // Of every priority, not only of what could run now.
        count = g_main_context_query(context, G_MAXINT, &timeout, entries.data(),
                                     gint(entries.size()));
    } while (count > gint(entries.size()));
    g_main_context_release(context);

    std::vector<int> result;
    for (const GPollFD &entry : entries) {
        if (entry.events & G_IO_IN)
            result.push_back(entry.fd);
    }
    return result;
}

// Scan codes are XKB key codes, on X11 and on Wayland.
std::optional<int> windowsKeyCodeAt(quint32 nativeScanCode)
{
    static constexpr auto keys = std::to_array<std::pair<quint32, int>>({
            {10, '1'},  {11, '2'},  {12, '3'},  {13, '4'},  {14, '5'},  {15, '6'},  {16, '7'},
            {17, '8'},  {18, '9'},  {19, '0'},  {20, 0xbd}, {21, 0xbb}, {24, 'Q'},  {25, 'W'},
            {26, 'E'},  {27, 'R'},  {28, 'T'},  {29, 'Y'},  {30, 'U'},  {31, 'I'},  {32, 'O'},
            {33, 'P'},  {34, 0xdb}, {35, 0xdd}, {38, 'A'},  {39, 'S'},  {40, 'D'},  {41, 'F'},
            {42, 'G'},  {43, 'H'},  {44, 'J'},  {45, 'K'},  {46, 'L'},  {47, 0xba}, {48, 0xde},
            {49, 0xc0}, {51, 0xdc}, {52, 'Z'},  {53, 'X'},  {54, 'C'},  {55, 'V'},  {56, 'B'},
            {57, 'N'},  {58, 'M'},  {59, 0xbc}, {60, 0xbe}, {61, 0xbf}, {94, 0xe2},
    });
    const auto key = std::find_if(keys.begin(), keys.end(),
                                  [=](const auto &entry) { return entry.first == nativeScanCode; });
    return key == keys.end() ? std::nullopt : std::optional(key->second);
}

KeySide keySide(quint32 nativeScanCode)
{
    switch (nativeScanCode) {
    case 37: // Control
    case 50: // Shift
    case 64: // Alt
    case 133: // Super
        return KeySide::Left;
    case 62:
    case 105:
    case 108:
    case 134:
        return KeySide::Right;
    default:
        return KeySide::None;
    }
}

// Qt keeps the name of its request to itself, but the portal lists them by program.
QStringList fileRequests()
{
    const QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return {};
    const QString parent = u"/org/freedesktop/portal/desktop/request/"_s
            + bus.baseService().mid(1).replace(u'.', u'_');
    // Answered at once, or not worth waiting for.
    constexpr int patience = 500;
    const QDBusMessage answer =
            bus.call(portalCall(parent, u"org.freedesktop.DBus.Introspectable"_s, u"Introspect"_s),
                     QDBus::Block, patience);
    QStringList requests;
    QXmlStreamReader xml(answer.arguments().value(0).toString());
    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement)
            continue;
        // Those that Qt makes for files begin like this.
        const QString name = xml.attributes().value("name"_L1).toString();
        if (name.startsWith("qt"_L1))
            requests << parent + u'/' + name;
    }
    return requests;
}

void closeFileRequests(const QStringList &requests)
{
    for (const QString &request : requests)
        QDBusConnection::sessionBus().send(
                portalCall(request, u"org.freedesktop.portal.Request"_s, u"Close"_s));
}

} // namespace wakaba::platform
