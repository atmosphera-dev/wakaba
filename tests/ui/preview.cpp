// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// Shows the look with fake data, or saves a picture of it:
//   wakaba_preview [--frame 1..6 | --screen NAME] [--size 900x560] [--capture file.png]

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QImage>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSurfaceFormat>
#include <QTextStream>
#include <QTimer>

using namespace Qt::StringLiterals;

int main(int argc, char *argv[])
{
    // Some software drivers otherwise pick 16 bit colors.
    QSurfaceFormat format;
    format.setRedBufferSize(8);
    format.setGreenBufferSize(8);
    format.setBlueBufferSize(8);
    QSurfaceFormat::setDefaultFormat(format);

    QGuiApplication app(argc, argv);

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addOption({u"frame"_s, u"Which frame of the approved look."_s, u"number"_s, u"1"_s});
    parser.addOption({u"screen"_s, u"Which screen of Wakaba's own; see Preview.qml."_s, u"name"_s});
    parser.addOption({u"size"_s, u"Size of the window."_s, u"WIDTHxHEIGHT"_s});
    parser.addOption({u"capture"_s, u"Save a picture and quit."_s, u"file"_s});
    parser.process(app);

    QQmlApplicationEngine engine;
    engine.setInitialProperties({{u"frame"_s, parser.value(u"frame"_s).toInt()},
                                 {u"screen"_s, parser.value(u"screen"_s)}});
    engine.loadFromModule("Wakaba.Fakes", "Preview");
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    if (!window)
        return 1;

    const QStringList size = parser.value(u"size"_s).split(u'x');
    if (size.size() == 2)
        window->resize(size.at(0).toInt(), size.at(1).toInt());

    const QString file = parser.value(u"capture"_s);
    if (!file.isEmpty()) {
        QTimer::singleShot(1000, window, [window, file] {
            const QImage picture = window->grabWindow();
            QTextStream(stdout) << picture.width() << 'x' << picture.height() << ' '
                                << window->rendererInterface()->graphicsApi() << '\n';
            QCoreApplication::exit(picture.save(file) ? 0 : 1);
        });
    }
    return app.exec();
}
