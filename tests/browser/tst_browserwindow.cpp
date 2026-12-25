// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "contexts.h"
#include "engine.h"
#include "pageserver.h"
#include "platform.h"

#include <QDir>
#include <QEventLoop>
#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>

#include <signal.h>

#include <ctime>
#include <functional>
#include <memory>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

const QColor white(0xff, 0xff, 0xff);
const QColor black(0x00, 0x00, 0x00);
const QColor gray(0x80, 0x80, 0x80);
const QColor red(0xc0, 0x10, 0x20);
const QColor green(0x00, 0xa0, 0x00);
const QColor blue(0x10, 0x40, 0xc0);

// Browser windows as the program opens them, with a size of our choice.
struct Browser
{
    Browser(Engine &engine, const QUrl &address, const QSize &size = {480, 360})
    {
        qml.setInitialProperties({
                {u"context"_s, QVariant::fromValue(engine.createNoProfileContext())},
                {u"address"_s, address},
                {u"visible"_s, false},
        });
        qml.loadFromModule("Wakaba", "BrowserWindow");
        if (qml.rootObjects().isEmpty())
            qFatal("The window can't be loaded");
        window = qobject_cast<QQuickWindow *>(qml.rootObjects().front());
        resize(size);
        window->show();
    }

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

// The color on screen, by device pixel.
QColor devicePixel(const Browser &browser, int x, int y)
{
    const QImage picture = browser.window->grabWindow();
    return picture.valid(x, y) ? picture.pixelColor(x, y) : QColor();
}

QColor pixel(const Browser &browser, double x, double y)
{
    const double scale = browser.window->effectiveDevicePixelRatio();
    return devicePixel(browser, int(x * scale), int(y * scale));
}

void sendKey(const Browser &browser, int key, quint32 scanCode, const QString &text = {},
             Qt::KeyboardModifiers modifiers = Qt::NoModifier)
{
    for (const auto type : {QEvent::KeyPress, QEvent::KeyRelease}) {
        QKeyEvent event(type, key, modifiers, scanCode, 0, 0, text);
        QCoreApplication::sendEvent(browser.window, &event);
    }
}

QQuickItem *findText(QQuickItem *item, const QString &text)
{
    if (item->isVisible() && item->property("text").toString() == text)
        return item;
    for (QQuickItem *child : item->childItems()) {
        if (QQuickItem *found = findText(child, text))
            return found;
    }
    return nullptr;
}

QList<pid_t> pageProcesses()
{
    const QString program = QFile::symLinkTarget(u"/proc/self/exe"_s);
    QList<pid_t> found;
    for (const QString &name : QDir(u"/proc"_s).entryList(QDir::Dirs)) {
        QFile commandLine(u"/proc/%1/cmdline"_s.arg(name));
        if (name.toInt() > 0 && commandLine.open(QIODevice::ReadOnly)
            && commandLine.readAll().contains("--type=renderer")
            && QFile::symLinkTarget(u"/proc/%1/exe"_s.arg(name)) == program)
            found << name.toInt();
    }
    return found;
}

} // namespace

class TestBrowserWindow : public QObject
{
    Q_OBJECT

public:
    explicit TestBrowserWindow(Engine &engine) : m_engine(engine) { }

private:
    Engine &m_engine;
    PageServer m_server;

    // Opens input.html and waits until it can be used.
    std::unique_ptr<Browser> openInputPage()
    {
        auto browser = std::make_unique<Browser>(m_engine, m_server.address(u"input.html"_s));
        const bool ready = QTest::qWaitForWindowActive(browser->window)
                && QTest::qWaitFor([&] { return m_server.said().contains(u"ready"_s); }, 15000)
                && QTest::qWaitFor([&] { return pixel(*browser, 160, 40) == gray; }, 15000);
        return ready ? std::move(browser) : nullptr;
    }

    void click(const Browser &browser, const QPoint &position,
               Qt::KeyboardModifiers modifiers = Qt::NoModifier)
    {
        QTest::mouseMove(browser.window, position);
        QTest::mouseClick(browser.window, Qt::LeftButton, modifiers, position);
    }

private slots:
    void init() { m_server.clear(); }

    void emptyWindow()
    {
        const Browser browser(m_engine, QUrl());
        QVERIFY(QTest::qWaitForWindowExposed(browser.window));
        QCOMPARE(pixel(browser, 100, 100), white);
        QVERIFY(m_server.requests().isEmpty());
    }

    void picture()
    {
        const Browser browser(m_engine, m_server.address(u"colors.html"_s));
        const auto check = [&](const QSize &size) {
            const double scale = browser.window->effectiveDevicePixelRatio();
            const int left = qRound(40 * scale);
            const int top = qRound(30 * scale);
            const int right = qRound(140 * scale) - 1;
            const int bottom = qRound(80 * scale) - 1;
            QTRY_COMPARE_WITH_TIMEOUT(pixel(browser, size.width() - 1, size.height() - 1), blue,
                                      15000);
            QCOMPARE(devicePixel(browser, left, top), red);
            QCOMPARE(devicePixel(browser, right, bottom), red);
            QCOMPARE(devicePixel(browser, left - 1, top), white);
            QCOMPARE(devicePixel(browser, left, top - 1), white);
            QCOMPARE(devicePixel(browser, right + 1, bottom), white);
            QCOMPARE(devicePixel(browser, right, bottom + 1), white);
            QCOMPARE(pixel(browser, size.width() - 60, size.height() - 40), blue);
            QCOMPARE(pixel(browser, size.width() - 61, size.height() - 1), white);
            QCOMPARE(pixel(browser, size.width() - 1, size.height() - 41), white);
            // Half a pixel high: only there when the page is really drawn at scale 2.
            if (scale == 2) {
                QCOMPARE(devicePixel(browser, 500, 60), black);
                QCOMPARE(devicePixel(browser, 500, 61), white);
            }
        };
        for (const QSize &size : {QSize(480, 360), QSize(560, 300), QSize(400, 380)}) {
            browser.resize(size);
            check(size);
            if (QTest::currentTestFailed())
                return;
        }
    }

    void click()
    {
        const auto browser = openInputPage();
        QVERIFY(browser);
        click(*browser, {70, 40});
        QTRY_COMPARE(pixel(*browser, 160, 40), green);
        QTRY_VERIFY(m_server.said().contains(u"click 1"_s));
    }

    void doubleClick()
    {
        const auto browser = openInputPage();
        QVERIFY(browser);
        QTest::mouseDClick(browser->window, Qt::LeftButton, {}, {40, 170});
        QTRY_VERIFY(m_server.said().contains(u"selected volcano"_s));
    }

    void typing()
    {
        const auto browser = openInputPage();
        QVERIFY(browser);
        QCOMPARE(pixel(*browser, 26, 92), white);
        click(*browser, {100, 110});

        sendKey(*browser, Qt::Key_H, 43, u"H"_s, Qt::ShiftModifier);
        sendKey(*browser, Qt::Key_I, 31, u"i"_s);
        sendKey(*browser, Qt::Key_J, 44, u"j"_s);
        QTRY_VERIFY(m_server.said().contains(u"text Hij"_s));
        sendKey(*browser, Qt::Key_Backspace, 22, u"\b"_s);
        QTRY_COMPARE(m_server.said().count(u"text Hi"_s), 2);
        sendKey(*browser, Qt::Key_Return, 36, u"\r"_s);
        QTRY_VERIFY(m_server.said().contains(u"text Hi\n"_s));
        // The low byte of the second letter is the code of the Escape key.
        sendKey(*browser, 0x0424, 38, u"Ф"_s, Qt::ShiftModifier);
        sendKey(*browser, 0x041b, 45, u"Л"_s, Qt::ShiftModifier);
        sendKey(*browser, 0x0416, 47, u"ж"_s);
        QTRY_VERIFY(m_server.said().contains(u"text Hi\nФЛж"_s));
        sendKey(*browser, 0, 0, u"😀"_s);
        QTRY_VERIFY(m_server.said().contains(u"text Hi\nФЛж😀"_s));

        // The text is on screen, too.
        const QImage picture = browser->window->grabWindow();
        const double scale = browser->window->effectiveDevicePixelRatio();
        int dark = 0;
        for (int y = int(84 * scale); y < int(104 * scale); ++y) {
            for (int x = int(23 * scale); x < int(45 * scale); ++x)
                dark += picture.pixelColor(x, y).lightness() < 100;
        }
        QVERIFY2(dark > 20, qPrintable(QString::number(dark)));
    }

    void inputMethod()
    {
        const auto browser = openInputPage();
        QVERIFY(browser);
        QQuickItem *item = browser->window->activeFocusItem();
        QVERIFY(!item->inputMethodQuery(Qt::ImEnabled).toBool());
        click(*browser, {100, 110});
        QTRY_VERIFY(item->inputMethodQuery(Qt::ImEnabled).toBool());

        QInputMethodEvent composing(u"に"_s, {});
        QCoreApplication::sendEvent(item, &composing);
        QTRY_VERIFY(m_server.said().contains(u"composing に"_s));
        const QRect field(20, 80, 200, 70);
        QTRY_VERIFY(
                field.contains(item->inputMethodQuery(Qt::ImCursorRectangle).toRectF().toRect()));
        QInputMethodEvent committed;
        committed.setCommitString(u"日"_s);
        QCoreApplication::sendEvent(item, &committed);
        QTRY_VERIFY(m_server.said().contains(u"text 日"_s));

        QInputMethodEvent again(u"x"_s, {});
        QCoreApplication::sendEvent(item, &again);
        QTRY_VERIFY(m_server.said().contains(u"text 日x"_s));
        QInputMethodEvent cancelled;
        QCoreApplication::sendEvent(item, &cancelled);
        QTRY_COMPARE(m_server.said().count(u"text 日"_s), 2);
    }

    void wheel()
    {
        const auto browser = openInputPage();
        QVERIFY(browser);
        QCOMPARE(pixel(*browser, 320, 150), red);
        QTest::wheelEvent(browser->window, QPointF(320, 300), {0, -120});
        QTRY_VERIFY(m_server.said().contains(u"scrolled to 120"_s));
        // The stripe ended at 200.
        QTRY_COMPARE(pixel(*browser, 320, 80), white);
        QCOMPARE(pixel(*browser, 320, 79), red);
        // A touchpad reports pixels, too.
        QTest::wheelEvent(browser->window, QPointF(320, 300), {0, 160}, {0, 20});
        QTRY_VERIFY(m_server.said().contains(u"scrolled to 100"_s));
        QTRY_COMPARE(pixel(*browser, 320, 99), red);
        QCOMPARE(pixel(*browser, 320, 100), white);
    }

    void selectWithMouse()
    {
        const auto browser = openInputPage();
        QVERIFY(browser);
        // The lowest option, wherever the menu opens.
        const auto lowestMenuLine = [&] {
            for (int y = 359; y > 270; --y) {
                if (pixel(*browser, 150, y) == green)
                    return y;
            }
            return 0;
        };
        QCOMPARE(lowestMenuLine(), 0);
        click(*browser, {100, 255});
        QTRY_VERIFY(lowestMenuLine() > 0);
        QTest::qWait(300);
        const int y = lowestMenuLine();
        click(*browser, {100, y - 5});
        QTRY_VERIFY(m_server.said().contains(u"chosen three"_s));
        QTRY_COMPARE(lowestMenuLine(), 0);
    }

    void selectWithKeys()
    {
        const auto browser = openInputPage();
        QVERIFY(browser);
        click(*browser, {100, 255});
        QTRY_COMPARE(pixel(*browser, 150, 300), green);
        QTest::qWait(300);
        sendKey(*browser, Qt::Key_Down, 116);
        sendKey(*browser, Qt::Key_Return, 36, u"\r"_s);
        QTRY_VERIFY(m_server.said().contains(u"chosen two"_s));
    }

    void cursor()
    {
        const auto browser = openInputPage();
        QVERIFY(browser);
        // The desktop's real pointer can enter the new window at any moment, so
        // ours points again until the cursor is right.
        const auto cursorAt = [&](const QPoint &position) {
            QTest::mouseMove(browser->window, position);
            QTest::mouseMove(browser->window, position + QPoint(1, 0));
            return browser->window->cursor().shape();
        };
        QTRY_COMPARE(cursorAt({60, 215}), Qt::PointingHandCursor);
        QTRY_COMPARE(cursorAt({100, 110}), Qt::IBeamCursor);
        QTRY_COMPARE(cursorAt({400, 300}), Qt::ArrowCursor);
    }

    void nothingIsRemembered()
    {
        const Browser browser(m_engine, m_server.address(u"cookies.html?first"_s));
        QTRY_COMPARE_WITH_TIMEOUT(m_server.said(), QStringList{u"first found [] []"_s}, 15000);
        browser.window->setProperty("address", m_server.address(u"cookies.html?second"_s));
        QTRY_COMPARE_WITH_TIMEOUT(m_server.said().last(), u"second found [] []"_s, 15000);
        browser.window->setProperty("address", m_server.address(u"cookies.html?first"_s));
        QTRY_COMPARE_WITH_TIMEOUT(m_server.said().size(), 3, 15000);
        QCOMPARE(m_server.said().last(), u"first found [] []"_s);
        // All three came from the server, although it allowed keeping them.
        QStringList pages = m_server.requests();
        pages.removeAll(u"/favicon.ico "_s);
        QCOMPARE(pages, QStringList(3, u"/cookies.html "_s));
    }

    void animation_data()
    {
        QTest::addColumn<bool>("windowAnimates");
        QTest::newRow("still window") << false;
        QTest::newRow("animated window") << true;
    }

    void animation()
    {
        QFETCH(bool, windowAnimates);
        Browser browser(m_engine, m_server.address(u"animation.html"_s));
        QVERIFY(QTest::qWaitForWindowExposed(browser.window));
        std::unique_ptr<QObject> decoration;
        if (windowAnimates) {
            QQmlComponent component(&browser.qml);
            component.setData("import QtQuick\n"
                              "Rectangle { width: 20; height: 20; y: 200; color: '#1040c0'\n"
                              "NumberAnimation on x { from: 0; to: 400; duration: 1000;"
                              " loops: Animation.Infinite } }",
                              QUrl());
            decoration.reset(component.create());
            auto *item = qobject_cast<QQuickItem *>(decoration.get());
            QVERIFY(item);
            item->setParentItem(browser.window->contentItem());
        }

        // Where a color starts in one line of the window, or -1.
        const auto find = [&](const QColor &color, int line) {
            const QImage picture = browser.window->grabWindow();
            const int y = int(line * browser.window->effectiveDevicePixelRatio());
            for (int x = 0; x < picture.width(); ++x) {
                if (picture.pixelColor(x, y) == color)
                    return x;
            }
            return -1;
        };
        QTRY_VERIFY_WITH_TIMEOUT(find(red, 110) >= 0, 15000);
        QSet<int> pagePlaces;
        QSet<int> windowPlaces;
        QTRY_VERIFY_WITH_TIMEOUT(
                pagePlaces.insert(find(red, 110)) != pagePlaces.end()
                        && windowPlaces.insert(find(blue, 210)) != windowPlaces.end()
                        && pagePlaces.size() > 30 && (!windowAnimates || windowPlaces.size() > 30),
                30000);

        // Without anybody asking for pictures, too.
        QSignalSpy frames(browser.window, &QQuickWindow::frameSwapped);
        QTRY_VERIFY_WITH_TIMEOUT(frames.size() > 60, 30000);
        const int before = find(red, 110);
        QTRY_VERIFY(find(red, 110) != before);
    }

    // The engine has ways to keep a processor busy with nothing. The worst one
    // starts a few seconds after the page was loaded.
    void stillPageLetsTheComputerRest()
    {
        const Browser browser(m_engine, m_server.address(u"colors.html"_s));
        QTRY_COMPARE_WITH_TIMEOUT(pixel(browser, 479, 359), blue, 15000);
        QTest::qWait(6000);
        const std::clock_t before = std::clock();
        // Not qWait(), which sleeps between its rounds.
        QEventLoop loop;
        QTimer::singleShot(1000, &loop, &QEventLoop::quit);
        loop.exec();
        // Processor time. Without these loops it is around 0.01.
        const double busy = double(std::clock() - before) / CLOCKS_PER_SEC;
        QVERIFY2(busy < 0.15, qPrintable(QString::number(busy)));
    }

    void stoppedPage()
    {
        const Browser browser(m_engine, m_server.address(u"colors.html"_s));
        QTRY_COMPARE_WITH_TIMEOUT(pixel(browser, 479, 359), blue, 15000);
        for (int round = 0; round < 2; ++round) {
            const QList<pid_t> processes = pageProcesses();
            QVERIFY(!processes.isEmpty());
            for (const pid_t process : processes)
                kill(process, SIGKILL);

            QQuickItem *content = browser.window->contentItem();
            QTRY_VERIFY(findText(content, u"This page stopped working"_s));
            QCOMPARE(pixel(browser, 479, 359), white);

            QQuickItem *button = findText(content, u"Reload"_s);
            QVERIFY(button);
            if (round == 0) {
                click(browser, button->mapToScene(button->boundingRect().center()).toPoint());
            } else {
                QVERIFY(QTest::qWaitForWindowActive(browser.window));
                sendKey(browser, Qt::Key_Return, 36, u"\r"_s);
            }
            QTRY_COMPARE_WITH_TIMEOUT(pixel(browser, 479, 359), blue, 15000);
            QVERIFY(!findText(content, u"This page stopped working"_s));
        }
    }

    void download()
    {
        QSKIP("Alloy 0.1.0 crashes as soon as anything is downloaded, before it asks us");
        const Browser browser(m_engine, m_server.address(u"refused.html"_s));
        QTRY_COMPARE_WITH_TIMEOUT(pixel(browser, 100, 155), QColor(0xff, 0xff, 0x00), 15000);
        click(browser, {30, 70});
        QTRY_VERIFY(m_server.requests().contains(u"/download "_s));
        click(browser, {60, 115});
        QTRY_VERIFY(m_server.said().contains(u"popup null"_s));
    }

    // Things Wakaba doesn't have yet.
    void refused()
    {
        const Browser browser(m_engine, m_server.address(u"refused.html"_s));
        QTRY_VERIFY_WITH_TIMEOUT(m_server.said().contains(u"script popup null"_s), 15000);
        QTRY_VERIFY(m_server.said().contains(u"confirmed false"_s));
        // A page takes no clicks before it was seen.
        const QColor yellow(0xff, 0xff, 0x00);
        QTRY_COMPARE_WITH_TIMEOUT(pixel(browser, 100, 155), yellow, 15000);

        click(browser, {60, 35});
        QTRY_VERIFY(m_server.said().contains(u"file cancelled"_s));
        click(browser, {60, 115});
        QTRY_VERIFY(m_server.said().contains(u"popup null"_s));
        click(browser, {30, 190}, Qt::ControlModifier);

        QTest::mouseMove(browser.window, {60, 155});
        QCOMPARE(pixel(browser, 100, 155), yellow);
        const QImage before = browser.window->grabWindow();
        QTest::mouseClick(browser.window, Qt::RightButton, {}, {60, 155});
        QTRY_VERIFY(m_server.said().contains(u"menu asked for"_s));
        QTest::qWait(500);
        QCOMPARE(browser.window->grabWindow().copy(0, 280, 960, 80), before.copy(0, 280, 960, 80));

        QVERIFY(!m_server.requests().contains(u"/colors.html "_s));
        QCOMPARE(QGuiApplication::topLevelWindows().size(), 1);
        // The page asks before it is left; nobody would see the question.
        browser.window->setProperty("address", m_server.address(u"colors.html"_s));
        QTRY_COMPARE_WITH_TIMEOUT(pixel(browser, 479, 359), blue, 15000);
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
    TestBrowserWindow test(engine);
    return QTest::qExec(&test, argc, argv);
}

#include "tst_browserwindow.moc"
