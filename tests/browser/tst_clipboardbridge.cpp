// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "contexts.h"
#include "engine.h"
#include "pageserver.h"
#include "platform.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDeadlineTimer>
#include <QGuiApplication>
#include <QImage>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QTest>

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

constexpr int patience = 15000;

// Runs a program while this one goes on working: it has to answer when the
// other one pastes. Nothing is returned when the program failed.
std::optional<QByteArray> run(const QString &program, const QStringList &arguments,
                              const QByteArray &input = {}, bool reads = true)
{
    QProcess process;
    // Never a pipe to this process. Programs that hold a clipboard stay in the
    // background and would keep it open, and Qt can't empty it while it waits
    // for the same program to read a large content.
    QTemporaryFile output;
    if (!output.open())
        return std::nullopt;
    process.setStandardOutputFile(reads ? output.fileName() : QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(program, arguments);
    process.write(input);
    process.closeWriteChannel();
    if (!QTest::qWaitFor([&] { return process.state() == QProcess::NotRunning; }, patience)
        || process.exitCode() != 0)
        return std::nullopt;
    QFile written(output.fileName());
    return written.open(QIODevice::ReadOnly) ? std::optional(written.readAll()) : std::nullopt;
}

struct Desktop
{
    const char *name;
    // The name of the format is added to these.
    QString copyProgram;
    QStringList copyArguments;
    QString pasteProgram;
    QStringList pasteArguments;

    bool copy(const QString &type, const QByteArray &data) const
    {
        return run(copyProgram, copyArguments + QStringList{type}, data, false).has_value();
    }
    QByteArray paste(const QString &type) const
    {
        return run(pasteProgram, pasteArguments + QStringList{type}).value_or("(nothing)");
    }
};

const Desktop wayland{"Wayland", u"wl-copy"_s, {u"-t"_s}, u"wl-paste"_s, {u"-n"_s, u"-t"_s}};
const Desktop x11{"X11",
                  u"xclip"_s,
                  {u"-selection"_s, u"clipboard"_s, u"-i"_s, u"-t"_s},
                  u"xclip"_s,
                  {u"-selection"_s, u"clipboard"_s, u"-o"_s, u"-t"_s}};

// The name that both kinds of programs use.
QString plainText(const Desktop &desktop)
{
    return &desktop == &x11 ? u"UTF8_STRING"_s : u"text/plain;charset=utf-8"_s;
}

// The value once it is as expected, or the last one when that takes too long.
template <typename Value>
Value eventually(const Value &expected, const std::function<Value()> &read)
{
    const QDeadlineTimer deadline(patience);
    Value value = read();
    while (value != expected && !deadline.hasExpired()) {
        QTest::qWait(100);
        value = read();
    }
    return value;
}

QByteArray textOf(const Desktop &desktop, const QByteArray &expected)
{
    return eventually<QByteArray>(expected, [&] { return desktop.paste(plainText(desktop)); });
}

QByteArray picture(const QColor &color)
{
    QImage image(50, 30, QImage::Format_RGB32);
    image.fill(color);
    QByteArray data;
    QBuffer buffer(&data);
    image.save(&buffer, "PNG");
    return data;
}

} // namespace

// Copies and pastes with real programs. Needs a Wayland desktop with an X
// server, wl-clipboard and xclip.
class TestClipboardBridge : public QObject
{
    Q_OBJECT

public:
    explicit TestClipboardBridge(Engine &engine) : m_engine(engine) { }

private:
    Engine &m_engine;
    PageServer m_server;
    std::unique_ptr<QQmlApplicationEngine> m_qml;
    QQuickWindow *m_window = nullptr;

    void press(int key, quint32 scanCode, const QString &text)
    {
        for (const auto type : {QEvent::KeyPress, QEvent::KeyRelease}) {
            QKeyEvent event(type, key, Qt::ControlModifier, scanCode, 0, 0, text);
            QCoreApplication::sendEvent(m_window, &event);
        }
    }

    // Presses one of the page's own copy buttons. Returns what the page says.
    QString pressButton(int y)
    {
        m_server.clear();
        QTest::mouseClick(m_window, Qt::LeftButton, {}, {60, y});
        (void)QTest::qWaitFor([&] { return !m_server.said().isEmpty(); }, patience);
        return m_server.said().join(u' ');
    }

    // What a paste into the page brings, by kind. Not into the text field, which
    // only takes text.
    QStringList pasteIntoPage()
    {
        m_server.clear();
        QTest::mouseClick(m_window, Qt::LeftButton, {}, {400, 300});
        press(Qt::Key_V, 55, u"\x16"_s);
        if (!QTest::qWaitFor([&] { return m_server.said().contains(u"pasted all"_s); }, patience))
            return {u"no paste"_s};
        QStringList result = m_server.said();
        result.removeAll(u"pasted all"_s);
        result.sort();
        return result;
    }

    // The expected paste as soon as there is one that starts like it, or all the
    // page got last. Some programs offer more than they were asked to.
    QString pageGets(const QString &expected)
    {
        return eventually<QString>(expected, [&] {
            const QStringList all = pasteIntoPage();
            const bool found = std::ranges::any_of(
                    all, [&](const QString &one) { return one.startsWith(expected); });
            return found ? expected : all.join(u' ');
        });
    }

    static QString pasted(const QString &kind, const QByteArray &data)
    {
        return u"pasted %1 %2 %3"_s.arg(kind)
                .arg(data.size())
                .arg(QLatin1StringView(
                        QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()));
    }

private slots:
    void initTestCase()
    {
        if (!QGuiApplication::platformName().startsWith("wayland"_L1)
            || qEnvironmentVariableIsEmpty("DISPLAY"))
            QSKIP("Needs a Wayland desktop with an X server");
        for (const QString &program : {u"wl-copy"_s, u"wl-paste"_s, u"xclip"_s}) {
            if (QStandardPaths::findExecutable(program).isEmpty())
                QSKIP("Needs wl-clipboard and xclip");
        }
        m_qml = std::make_unique<QQmlApplicationEngine>();
        m_qml->setInitialProperties({
                {u"context"_s, QVariant::fromValue(m_engine.createNoProfileContext())},
                {u"address"_s, m_server.address(u"clipboard.html"_s)},
        });
        m_qml->loadFromModule("Wakaba", "BrowserWindow");
        QVERIFY(!m_qml->rootObjects().isEmpty());
        m_window = qobject_cast<QQuickWindow *>(m_qml->rootObjects().front());
        QVERIFY(QTest::qWaitForWindowActive(m_window));
        QTRY_VERIFY_WITH_TIMEOUT(m_server.said().contains(u"ready"_s), patience);
        // Clicks are lost before the page is on screen.
        QTRY_COMPARE_WITH_TIMEOUT(m_window->grabWindow().pixelColor(400, 300), QColor(Qt::yellow),
                                  patience);
    }

    void cleanupTestCase()
    {
        m_qml.reset();
        run(u"wl-copy"_s, {u"--clear"_s});
    }

    void textFromPage()
    {
        QCOMPARE(pressButton(100), u"button copied"_s);
        const QByteArray expected = "Вулкан 1";
        for (const Desktop *desktop : {&wayland, &x11})
            QCOMPARE(textOf(*desktop, expected), expected);
    }

    void typedCopyFromPage()
    {
        QTest::mouseClick(m_window, Qt::LeftButton, {}, {60, 40});
        for (const QChar letter : u"Лава"_s) {
            QKeyEvent event(QEvent::KeyPress, 0, Qt::NoModifier, letter);
            QCoreApplication::sendEvent(m_window, &event);
        }
        press(Qt::Key_A, 38, u"\x01"_s);
        press(Qt::Key_C, 54, u"\x03"_s);
        const QByteArray expected = "Лава";
        for (const Desktop *desktop : {&wayland, &x11})
            QCOMPARE(textOf(*desktop, expected), expected);
    }

    void largeTextFromPage()
    {
        QCOMPARE(pressButton(220), u"large copied"_s);
        const QByteArray expected = QByteArray("Огонь ").repeated(480000);
        for (const Desktop *desktop : {&wayland, &x11})
            QVERIFY(textOf(*desktop, expected) == expected);
    }

    void allKindsFromPage()
    {
        QCOMPARE(pressButton(160), u"rich copied"_s);
        for (const Desktop *desktop : {&wayland, &x11}) {
            QCOMPARE(textOf(*desktop, "volcano"), "volcano");
            QVERIFY2(desktop->paste(u"text/html"_s).contains("<b>volcano</b>"), desktop->name);
            const QImage image = QImage::fromData(desktop->paste(u"image/png"_s), "PNG");
            QCOMPARE(image.size(), QSize(60, 40));
            // The engine's canvas may be off by one.
            const QColor color = image.pixelColor(30, 20);
            QVERIFY2(color.red() > 250 && color.green() < 5 && color.blue() < 5,
                     qPrintable(color.name()));
        }
    }

    void intoPage_data()
    {
        QTest::addColumn<bool>("fromX11");
        QTest::addColumn<QString>("type");
        QTest::addColumn<QByteArray>("data");

        for (const Desktop *desktop : {&wayland, &x11}) {
            const auto row = [&](const char *what) -> QTestData & {
                return QTest::addRow("%s, %s", desktop->name, what) << (desktop == &x11);
            };
            row("text") << plainText(*desktop) << QByteArray("lava");
            row("Cyrillic") << plainText(*desktop) << QByteArray("Вулкан");
            row("5 MB") << plainText(*desktop) << QByteArray("Пепел ").repeated(480000);
            row("HTML") << u"text/html"_s << QByteArray("<i>пепел</i>");
            row("picture") << u"image/png"_s << picture(Qt::blue);
        }
    }

    void intoPage()
    {
        QFETCH(bool, fromX11);
        QFETCH(QString, type);
        QFETCH(QByteArray, data);
        const Desktop &desktop = fromX11 ? x11 : wayland;
        QVERIFY(desktop.copy(type, data));
        const QString kind = type == plainText(desktop) ? u"text/plain"_s : type;
        // The engine writes pictures anew.
        const QString expected = kind == u"image/png" ? u"pasted image/png"_s : pasted(kind, data);
        QCOMPARE(pageGets(expected), expected);
        // Nothing came back from the bridge: the program still has its copy.
        QCOMPARE(desktop.paste(type), data);
    }

    void backIntoPage()
    {
        QCOMPARE(pressButton(160), u"rich copied"_s);
        QCOMPARE(textOf(wayland, "volcano"), "volcano");
        QVERIFY(pasteIntoPage().contains(pasted(u"text/plain"_s, "volcano")));
    }

    void clearedElsewhere()
    {
        QVERIFY(wayland.copy(plainText(wayland), "secret"));
        QCOMPARE(pageGets(pasted(u"text/plain"_s, "secret")), pasted(u"text/plain"_s, "secret"));
        QVERIFY(run(u"wl-copy"_s, {u"--clear"_s}));
        QCOMPARE(eventually<QStringList>({}, [&] { return pasteIntoPage(); }), QStringList());
        QCOMPARE(x11.paste(plainText(x11)), "(nothing)");
    }

    void selectedTextIsLeftAlone()
    {
        QVERIFY(run(u"wl-copy"_s, {u"--primary"_s, u"selected"_s}, {}, false));
        QCOMPARE(pressButton(100), u"button copied"_s);
        QTRY_VERIFY_WITH_TIMEOUT(wayland.paste(plainText(wayland)).startsWith("Вулкан"), patience);
        QCOMPARE(run(u"wl-paste"_s, {u"--primary"_s, u"-n"_s}).value_or("(nothing)"), "selected");
    }

    void quickAlternation_data()
    {
        QTest::addColumn<bool>("pageLast");
        QTest::newRow("page last") << true;
        QTest::newRow("Wayland program last") << false;
    }

    void quickAlternation()
    {
        QFETCH(bool, pageLast);
        // The page counts its copies.
        QCOMPARE(pressButton(100), u"button copied"_s);
        QTRY_VERIFY_WITH_TIMEOUT(wayland.paste(plainText(wayland)).startsWith("Вулкан "), patience);
        int count = wayland.paste(plainText(wayland)).split(' ').last().toInt();

        QByteArray last;
        for (int i = 0; i < 20; ++i) {
            if ((i % 2 == 1) == pageLast) {
                QCOMPARE(pressButton(100), u"button copied"_s);
                last = "Вулкан " + QByteArray::number(++count);
                // Only then it is made, like that of the other program when it
                // returns. Of two at the same moment either may be the last.
                QCOMPARE(textOf(wayland, last), last);
            } else {
                last = "Гейзер " + QByteArray::number(i);
                QVERIFY(wayland.copy(plainText(wayland), last));
            }
        }
        for (const Desktop *desktop : {&wayland, &x11})
            QCOMPARE(textOf(*desktop, last), last);
        QCOMPARE(pageGets(pasted(u"text/plain"_s, last)), pasted(u"text/plain"_s, last));
        // And it stays that way.
        QTest::qWait(1000);
        for (const Desktop *desktop : {&wayland, &x11})
            QCOMPARE(desktop->paste(plainText(*desktop)), last);
    }
};

int main(int argc, char **argv)
{
    if (const auto exitCode = Engine::runHelperProcess(argc, argv))
        return *exitCode;
    platform::prepareProcess();
    QGuiApplication app(argc, argv);
    QGuiApplication::setQuitOnLastWindowClosed(false);
    Engine engine;
    if (!engine.start(argc, argv))
        return 1;
    TestClipboardBridge test(engine);
    return QTest::qExec(&test, argc, argv);
}

#include "tst_clipboardbridge.moc"
