// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "contexts.h"
#include "engine.h"
#include "platform.h"
#include "startaddress.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>

#include <cstdio>

using namespace wakaba;

int main(int argc, char **argv)
{
    if (const auto exitCode = Engine::runHelperProcess(argc, argv))
        return *exitCode;

    // Wakaba leaves nothing on disk that the user didn't ask for.
    platform::prepareProcess();
    QCoreApplication::setAttribute(Qt::AA_DisableShaderDiskCache);

    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("wakaba"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Wakaba"));

    const auto address = startAddress(QCoreApplication::arguments().sliced(1));
    if (!address) {
        std::fputs("Usage: wakaba [address of a web page]\n", stderr);
        return 2;
    }

    Engine engine;
    if (!engine.start(argc, argv)) {
        std::fputs("Wakaba can't start: the Alloy engine didn't start.\n", stderr);
        return 1;
    }

    int exitCode = 1;
    {
        QQmlApplicationEngine qml;
        BrowsingContext *context = engine.createNoProfileContext();
        qml.setInitialProperties({
                {QStringLiteral("context"), QVariant::fromValue(context)},
                {QStringLiteral("address"), *address},
        });
        qml.loadFromModule("Wakaba", "BrowserWindow");
        if (!qml.rootObjects().isEmpty()) {
            context->endWith(qml.rootObjects().front());
            exitCode = QGuiApplication::exec();
        }
    }
    engine.stop();
    return exitCode;
}
