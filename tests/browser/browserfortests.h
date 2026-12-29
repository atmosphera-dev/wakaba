// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "contexts.h"
#include "engine.h"
#include "pageserver.h"
#include "platform.h"

#include <QDir>
#include <QEventLoop>
#include <QGuiApplication>
#include <QImage>
#include <QKeyEvent>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>

#include <signal.h>

#include <functional>
#include <memory>
#include <utility>

// What the tests with real pages in real windows share.

namespace wakaba {
// For what depends on pages and other programs.
inline constexpr int patience = 15000;

// Waits as the program does, which handles events all the time. QTest::qWaitFor() sleeps for
// 10 ms after each round, so whatever needs many rounds takes far longer than for a user.
inline bool waitFor(const std::function<bool()> &condition, int timeout = patience)
{
    QEventLoop loop;
    QTimer look;
    QObject::connect(&look, &QTimer::timeout, &loop, [&] {
        if (condition())
            loop.quit();
    });
    look.start(10);
    QTimer::singleShot(timeout, &loop, &QEventLoop::quit);
    loop.exec();
    return condition();
}
} // namespace wakaba

// A window with a page, with a size of our choice.
struct Browser
{
    // Without a file, the window of the program.
    Browser(wakaba::Engine &engine, const QUrl &address, const QSize &size, const QUrl &file = {})
    {
        wakaba::BrowsingContext *context = engine.createNoProfileContext();
        qml.setInitialProperties({
                {QStringLiteral("context"), QVariant::fromValue(context)},
                {QStringLiteral("address"), address},
                {QStringLiteral("visible"), false},
        });
        if (file.isEmpty())
            qml.loadFromModule("Wakaba", "BrowserWindow");
        else
            qml.load(file);
        if (qml.rootObjects().isEmpty())
            qFatal("The window can't be loaded");
        window = qobject_cast<QQuickWindow *>(qml.rootObjects().front());
        context->endWith(window);
        resize(size);
        window->show();
    }

    // One that is open already, and belongs to somebody else.
    explicit Browser(QQuickWindow *open) : window(open) { }

    // Compositors that arrange windows themselves only respect a fixed size.
    void resize(const QSize &size) const
    {
        window->setMinimumSize(size);
        window->setMaximumSize(size);
        window->resize(size);
    }

    QQmlApplicationEngine qml;
    QQuickWindow *window = nullptr;
};

// Saves what the window shows at this size, once two pictures in a row are the same. A
// picture has device pixels, a window's size doesn't.
inline bool saveStableCapture(QQuickWindow *window, const QString &file, const QSize &size)
{
    QImage picture;
    const bool isStable = QTest::qWaitFor(
            [&] {
                // A compositor can still answer to an earlier size, and undo this one.
                if (window->size() != size)
                    Browser(window).resize(size);
                const QImage last = std::exchange(picture, window->grabWindow());
                const QSizeF pixels = QSizeF(size) * window->effectiveDevicePixelRatio();
                return !last.isNull() && last == picture && picture.size() == pixels.toSize();
            },
            wakaba::patience);
    if (!isStable)
        qWarning() << "No picture of" << size << "but" << picture.size() << "of" << window->size();
    return isStable && picture.save(file);
}

// The color on screen, by device pixel.
inline QColor devicePixel(const Browser &browser, int x, int y)
{
    const QImage picture = browser.window->grabWindow();
    return picture.valid(x, y) ? picture.pixelColor(x, y) : QColor();
}

inline QColor pixel(const Browser &browser, double x, double y)
{
    const double scale = browser.window->effectiveDevicePixelRatio();
    return devicePixel(browser, int(x * scale), int(y * scale));
}

inline void sendKey(const Browser &browser, int key, quint32 scanCode, const QString &text = {},
                    Qt::KeyboardModifiers modifiers = Qt::NoModifier)
{
    for (const auto type : {QEvent::KeyPress, QEvent::KeyRelease}) {
        QKeyEvent event(type, key, modifiers, scanCode, 0, 0, text);
        QCoreApplication::sendEvent(browser.window, &event);
    }
}

inline QList<pid_t> pageProcesses()
{
    const QString program = QFile::symLinkTarget(QStringLiteral("/proc/self/exe"));
    QList<pid_t> found;
    for (const QString &name : QDir(QStringLiteral("/proc")).entryList(QDir::Dirs)) {
        QFile commandLine(QStringLiteral("/proc/%1/cmdline").arg(name));
        if (name.toInt() > 0 && commandLine.open(QIODevice::ReadOnly)
            && commandLine.readAll().contains("--type=renderer")
            && QFile::symLinkTarget(QStringLiteral("/proc/%1/exe").arg(name)) == program)
            found << name.toInt();
    }
    return found;
}

template <typename Test>
int runBrowserTest(int argc, char **argv)
{
    if (const auto exitCode = wakaba::Engine::runHelperProcess(argc, argv))
        return *exitCode;
    wakaba::platform::prepareProcess();
    QGuiApplication app(argc, argv);
    QGuiApplication::setQuitOnLastWindowClosed(false);
    wakaba::Engine engine;
    if (!engine.start(argc, argv))
        return 1;
    Test test(engine);
    return QTest::qExec(&test, argc, argv);
}

#define WAKABA_BROWSER_TEST_MAIN(Test)           \
    int main(int argc, char **argv)              \
    {                                            \
        return runBrowserTest<Test>(argc, argv); \
    }
