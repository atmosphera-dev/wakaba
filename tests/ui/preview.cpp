// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// Shows the look with fake data, or saves a picture of it. It can also write
// Wakaba's own pages into a folder, to look at them in any browser:
//   wakaba_preview [--frame 1..6|11..18 | --screen NAME] [--size 900x560]
//                  [--capture file.png]
//   wakaba_preview --write-pages folder

#include "localpage.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSurfaceFormat>
#include <QTextStream>
#include <QTimer>

#include <utility>

using namespace Qt::StringLiterals;

namespace {

bool writePages(const QDir &folder)
{
    using wakaba::LocalPage;
    const wakaba::LocalPageDetails site{
            .address = QUrl(u"https://fieldbook.example/earth/volcanoes"_s),
            .reason = u"This site shows flashing images."_s,
    };
    const wakaba::LocalPageDetails misspelled{.address = QUrl(u"https://volcanos.exampel"_s)};
    const QHash<QString, QString> pages{
            {u"not-an-address"_s, localPage(LocalPage::NotAnAddress)},
            {u"no-such-place"_s, localPage(LocalPage::NoSuchPlace, misspelled)},
            {u"no-answer"_s, localPage(LocalPage::NoAnswer, site)},
            {u"damaged"_s, localPage(LocalPage::Damaged, site)},
            {u"not-safe"_s, localPage(LocalPage::NotSafe, site)},
            {u"blocked"_s, localPage(LocalPage::Blocked, site)},
            {u"stopped"_s, localPage(LocalPage::Stopped, site)},
    };
    for (const auto &[name, html] : pages.asKeyValueRange()) {
        QFile file(folder.filePath(name + u".html"_s));
        if (!file.open(QIODevice::WriteOnly) || file.write(html.toUtf8()) < 0)
            return false;
    }
    return true;
}

} // namespace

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
    parser.addOption({u"write-pages"_s, u"Write Wakaba's own pages and quit."_s, u"folder"_s});
    parser.process(app);
    if (parser.isSet(u"write-pages"_s))
        return writePages(QDir(parser.value(u"write-pages"_s))) ? 0 : 1;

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
        // A while after the first picture, however long that takes.
        auto *delay = new QTimer(window);
        delay->setSingleShot(true);
        delay->setInterval(1500);
        QObject::connect(window, &QQuickWindow::frameSwapped, delay,
                         [delay, started = false]() mutable {
                             if (!std::exchange(started, true))
                                 delay->start();
                         });
        QObject::connect(delay, &QTimer::timeout, window, [window, file] {
            const QImage picture = window->grabWindow();
            QTextStream(stdout) << picture.width() << 'x' << picture.height() << ' '
                                << window->rendererInterface()->graphicsApi() << '\n';
            QCoreApplication::exit(picture.save(file) ? 0 : 1);
        });
    }
    return app.exec();
}
