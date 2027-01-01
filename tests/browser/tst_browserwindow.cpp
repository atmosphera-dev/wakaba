// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// Pages in a window with nothing else in it.

#include "browserfortests.h"
#include "windowfortests.h"

#include "pageview.h"
#include "pointingdevices.h"
#include "pageclient.h"
#include "include/cef_request.h"

#include <QEventLoop>
#include <QInputMethodEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QQmlComponent>
#include <QTcpSocket>

#include <ctime>
#include <utility>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

const QColor white(0xff, 0xff, 0xff);
const QColor black(0x00, 0x00, 0x00);
const QColor gray(0x80, 0x80, 0x80);
const QColor red(0xc0, 0x10, 0x20);
const QColor green(0x00, 0xa0, 0x00);
const QColor blue(0x10, 0x40, 0xc0);

struct BareBrowser : Browser
{
    BareBrowser(Engine &engine, const QUrl &address)
        : Browser(engine, address, {480, 360}, QUrl(u"qrc:/BareWindow.qml"_s))
    {
    }
};

class BeforeQueuedCall : public QObject
{
public:
    std::function<void()> action;
    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() == QEvent::MetaCall && action)
            std::exchange(action, {})();
        return false;
    }
};

// Sends a page, but not its end until finish().
class HeldDocument : public QTcpServer
{
public:
    HeldDocument()
    {
        if (!listen(QHostAddress::LocalHost))
            qFatal("The held page server can't listen");
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (auto *socket = nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, this, [this, socket] { answer(socket); });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }

    QUrl address(const QString &path = u"slow"_s) const
    {
        return QUrl(u"http://127.0.0.1:%1/%2"_s.arg(serverPort()).arg(path));
    }
    void finish()
    {
        for (const auto &socket : std::exchange(m_waiting, {})) {
            if (socket && socket->state() == QAbstractSocket::ConnectedState) {
                socket->write(tail());
                socket->disconnectFromHost();
            }
        }
    }
    bool hold = true;
    // Hears what is asked for, and says nothing.
    bool silent = false;
    // Where "moved" sends the browser.
    QUrl movedTo;
    int requests = 0;

private:
    static QByteArray tail()
    {
        return "<script>document.title='Completed first'</script></body></html>";
    }
    void answer(QTcpSocket *socket)
    {
        if (!socket->peek(socket->bytesAvailable()).contains("\r\n\r\n"))
            return;
        const QByteArray path = socket->readAll().split(' ').value(1);
        ++requests;
        if (silent)
            return;
        if (path == "/moved") {
            socket->write(
                    "HTTP/1.1 302 Found\r\nConnection: close\r\nContent-Length: 0\r\nLocation: "
                    + movedTo.toEncoded() + "\r\n\r\n");
            socket->disconnectFromHost();
            return;
        }
        const QByteArray body =
                "<html><head><title>Waiting</title></head><body>" + QByteArray(4096, ' ');
        socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nCache-Control: no-store\r\n"
                      "Connection: close\r\nContent-Length: "
                      + QByteArray::number(body.size() + tail().size()) + "\r\n\r\n" + body);
        if (hold)
            m_waiting << socket;
        else {
            socket->write(tail());
            socket->disconnectFromHost();
        }
    }
    QList<QPointer<QTcpSocket>> m_waiting;
};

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

} // namespace

class TestBrowserWindow : public QObject
{
    Q_OBJECT

public:
    explicit TestBrowserWindow(Engine &engine) : m_engine(engine) { }

public slots:
    void noteAddress() { m_addresses << sender()->property("address").toString(); }

private:
    Engine &m_engine;
    PageServer m_server;
    QStringList m_addresses;

    // Opens input.html and waits until it can be used.
    std::unique_ptr<Browser> openInputPage()
    {
        auto browser = std::make_unique<BareBrowser>(m_engine, m_server.address(u"input.html"_s));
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

    void reportInputState(PageView *view)
    {
        run(view,
            u"requestAnimationFrame(() => requestAnimationFrame(() => {"
            "const t = document.getElementById('text');"
            "fetch('/say?' + encodeURIComponent('state ' +"
            " JSON.stringify([t.value, t.selectionStart, t.selectionEnd]))); }));"_s);
    }

    static QQuickItem *addressField(const Window &browser)
    {
        return findItem(browser.window->contentItem(),
                        [](QQuickItem *item) { return item->inherits("QQuickTextField"); });
    }
    // From here on, m_addresses gets every address that the row shows.
    bool watchAddress(const Window &browser)
    {
        m_addresses.clear();
        const QQuickItem *field = addressField(browser);
        return field && connect(field, SIGNAL(addressChanged()), this, SLOT(noteAddress()));
    }
    QString shownAddresses() const { return m_addresses.join(u' '); }
    void enterAddress(const Window &browser, const QUrl &address)
    {
        browser.click(addressField(browser));
        QTest::keySequence(browser.window, QKeySequence::SelectAll);
        for (const QChar letter : address.toString())
            QTest::keyClick(browser.window, letter.toLatin1());
        QTest::keyClick(browser.window, Qt::Key_Return);
    }
    void coverWithLink(PageView *view, const QUrl &address)
    {
        run(view,
            u"const a = document.createElement('a'); a.href = '%1';"
            "a.style.cssText = 'position: fixed; inset: 0; background: lime';"
            "document.body.append(a);"_s.arg(address.toString()));
    }
    // One right after the other, as if the kid had clicked them.
    void followAddresses(PageView *view, const QList<QUrl> &addresses)
    {
        QJsonArray urls;
        for (const QUrl &address : addresses)
            urls << address.toString();
        const QString encoded =
                QString::fromUtf8(QJsonDocument(urls).toJson(QJsonDocument::Compact));
        run(view,
            u"for (const url of %1) { const a = document.createElement('a');"
            "a.href = url; document.body.append(a); a.click(); }"_s.arg(encoded));
    }

private slots:
    void releasedClientAllowsOnlyItsBlankTeardown()
    {
        CefRefPtr<PageClient> client = new PageClient({}, {}, nullptr, nullptr);
        client->release();
        CefRefPtr<CefRequest> request = CefRequest::Create();
        QVERIFY(request);
        for (const auto &address : {"https://site.example/", "file:///home/tester/private",
                                   "about:blank#another", "data:text/html,another"}) {
            request->SetURL(address);
            QVERIFY(client->OnBeforeBrowse(nullptr, nullptr, request, false, false));
        }
        request->SetURL("about:blank");
        QVERIFY(!client->OnBeforeBrowse(nullptr, nullptr, request, false, false));
    }

    void init() { m_server.clear(); }

    void emptyWindow()
    {
        const BareBrowser browser(m_engine, QUrl());
        QVERIFY(QTest::qWaitForWindowExposed(browser.window));
        QCOMPARE(pixel(browser, 100, 100), white);
        QVERIFY(m_server.requests().isEmpty());
    }

    void newerAddressWinsOverQueuedRetry()
    {
        PageServer unavailable;
        const QUrl retry = unavailable.address(u"missing"_s);
        unavailable.close();
        const BareBrowser browser(m_engine, retry);
        auto *view = browser.window->findChild<PageView *>();
        QVERIFY(view);
        QVERIFY(QTest::qWaitForWindowActive(browser.window));
        QTRY_VERIFY_WITH_TIMEOUT(view->isOwnPage() && !view->isLoading(), patience);
        BeforeQueuedCall beforeRetry;
        bool openedNewer = false;
        beforeRetry.action = [&] {
            openedNewer = true;
            view->open(m_server.address(u"dialogs.html"_s));
        };
        view->installEventFilter(&beforeRetry);
        run(view, u"document.querySelector('a').click()"_s);
        QTRY_VERIFY(openedNewer);
        QTRY_COMPARE_WITH_TIMEOUT(view->title(), u"Dialogs"_s, patience);
        QCOMPARE(view->shownAddress(), m_server.address(u"dialogs.html"_s).toString());
    }

    void newerAddressWinsDuringNavigation_data()
    {
        QTest::addColumn<QString>("moment");
        QTest::addColumn<bool>("link");
        for (const auto *moment : {"slow load", "reload", "after Stop", "twice quickly"}) {
            QTest::addRow("%s, address row", moment) << QString::fromLatin1(moment) << false;
            QTest::addRow("%s, link", moment) << QString::fromLatin1(moment) << true;
        }
    }
    void newerAddressWinsDuringNavigation()
    {
        QFETCH(QString, moment);
        QFETCH(bool, link);
        HeldDocument first;
        first.hold = moment == u"slow load" || moment == u"after Stop";
        const Window browser(m_engine, first.address());
        QVERIFY(QTest::qWaitForWindowActive(browser.window));
        QTRY_COMPARE_WITH_TIMEOUT(browser.view->title(),
                                  first.hold ? u"Waiting"_s : u"Completed first"_s, patience);
        if (first.hold)
            QVERIFY(browser.view->isLoading());
        else
            QTRY_VERIFY(!browser.view->isLoading());
        if (moment == u"reload") {
            first.hold = true;
            if (link) {
                // The old page stays until the click. It has to be a real one: Alloy ignores
                // where a script goes while a page that Wakaba asked for is on its way.
                first.silent = true;
                coverWithLink(browser.view, m_server.address(u"dialogs.html"_s));
                // A page that has shown nothing yet gets no clicks.
                const QPoint inside = browser.place(100, 100);
                QTRY_COMPARE(pixel(browser, inside.x(), inside.y()), QColor(Qt::green));
            }
            browser.view->reload();
            QTRY_VERIFY(first.requests >= 2 && browser.view->isLoading());
        } else if (moment == u"after Stop") {
            browser.view->stop();
            QVERIFY(!browser.view->isLoading());
        }

        const QUrl last = m_server.address(u"dialogs.html"_s);
        QList<QUrl> asked{last};
        if (moment == u"twice quickly") {
            first.hold = true;
            asked.prepend(first.address(u"intermediate"_s));
        }
        QVERIFY(watchAddress(browser));
        if (link && moment == u"reload") {
            browser.click(browser.view);
        } else if (link) {
            followAddresses(browser.view, asked);
        } else {
            for (const QUrl &address : std::as_const(asked))
                enterAddress(browser, address);
        }
        QTRY_COMPARE_WITH_TIMEOUT(browser.view->title(), u"Dialogs"_s, patience);
        QTRY_VERIFY(!browser.view->isLoading());
        first.finish();
        QCOMPARE(browser.view->shownAddress(), last.toString());
        QCOMPARE(browser.view->pendingAddress(), QString());
        QVERIFY(!browser.view->isOwnPage());
        // What was entered stays, and the old page's address doesn't come back in between.
        QCOMPARE(shownAddresses(),
                 (link ? QStringList{last.toString()} : QUrl::toStringList(asked)).join(u' '));
    }

    // The site sends the kid elsewhere, and an earlier page can still arrive before that.
    void redirectEndsTheAddressAskedFor()
    {
        HeldDocument first;
        first.hold = false;
        const Window browser(m_engine, first.address());
        QVERIFY(QTest::qWaitForWindowActive(browser.window));
        QTRY_COMPARE_WITH_TIMEOUT(browser.view->title(), u"Completed first"_s, patience);
        QTRY_VERIFY(!browser.view->isLoading());
        first.hold = true;
        first.movedTo = m_server.address(u"dialogs.html"_s);
        const QList<QUrl> asked{first.address(u"intermediate"_s), first.address(u"moved"_s)};
        QVERIFY(watchAddress(browser));
        for (const QUrl &address : asked)
            enterAddress(browser, address);
        QTRY_COMPARE_WITH_TIMEOUT(browser.view->title(), u"Dialogs"_s, patience);
        QTRY_VERIFY(!browser.view->isLoading());
        QCOMPARE(browser.view->pendingAddress(), QString());
        QCOMPARE(shownAddresses(), QUrl::toStringList(asked + QList{first.movedTo}).join(u' '));
    }

    void sameAddressAfterFailureTriesAgain_data()
    {
        QTest::addColumn<bool>("link");
        QTest::newRow("address row") << false;
        QTest::newRow("link of the own page") << true;
    }
    void sameAddressAfterFailureTriesAgain()
    {
        QFETCH(bool, link);
        PageServer server;
        const QUrl address = server.address(u"strict.html"_s);
        const auto port = server.serverPort();
        server.close();
        const Window browser(m_engine, address);
        QVERIFY(QTest::qWaitForWindowActive(browser.window));
        QTRY_VERIFY_WITH_TIMEOUT(browser.view->isOwnPage() && !browser.view->isLoading(), patience);
        QVERIFY(server.listen(QHostAddress::LocalHost, port));
        if (link)
            run(browser.view, u"document.querySelector('a').click()"_s);
        else
            enterAddress(browser, address);
        QTRY_COMPARE_WITH_TIMEOUT(browser.view->title(), u"Strict"_s, patience);
        QTRY_VERIFY(!browser.view->isLoading());
        QVERIFY(!browser.view->isOwnPage());
        QCOMPARE(browser.view->shownAddress(), address.toString());
        QVERIFY(!browser.view->canGoBack());
    }

    void addressAskedForBeforeThereIsAPage()
    {
        PageView view;
        const QUrl first(u"https://first.example/"_s);
        const QUrl last(u"https://last.example/"_s);
        for (const QUrl &address : {first, last}) {
            view.open(address);
            QCOMPARE(view.pendingAddress(), address.toString());
            QCOMPARE(view.shownAddress(), QString());
        }
        view.stop();
        QCOMPARE(view.pendingAddress(), QString());
        view.reload();
        QCOMPARE(view.pendingAddress(), last.toString());
        view.showNotAnAddress();
        QCOMPARE(view.pendingAddress(), QString());
        QCOMPARE(view.shownAddress(), QString());
    }

    void addressAskedForIsNotThePage()
    {
        const QString there = m_server.address(u"dialogs.html"_s).toString();
        const QString last = m_server.address(u"strict.html"_s).toString();
        const Window browser(m_engine, QUrl(there));
        QVERIFY(QTest::qWaitForWindowActive(browser.window));
        QTRY_COMPARE_WITH_TIMEOUT(browser.view->title(), u"Dialogs"_s, patience);
        QTRY_VERIFY(!browser.view->isLoading());
        run(browser.view,
            u"document.body.innerHTML = '<a href=\"/strict.html\" style=\"position:"
            "fixed; inset: 0\">All of it</a>'; document.title = 'One link'"_s);
        QTRY_COMPARE(browser.view->title(), u"One link"_s);
        QVERIFY(watchAddress(browser));
        QTcpServer silent;
        QVERIFY(silent.listen(QHostAddress::LocalHost));
        const QString asked = u"http://127.0.0.1:%1/"_s.arg(silent.serverPort());
        browser.view->open(QUrl(asked));
        QTRY_VERIFY(silent.hasPendingConnections());
        QCOMPARE(browser.view->shownAddress(), there);
        QCOMPARE(browser.view->pendingAddress(), asked);
        QCOMPARE(shownAddresses(), asked);

        // The kid follows a link instead, and nobody waits for the other page any more.
        browser.click(browser.view);
        QTRY_COMPARE_WITH_TIMEOUT(browser.view->title(), u"Strict"_s, patience);
        QCOMPARE(shownAddresses(), QStringList({asked, there, last}).join(u' '));
    }

    // The address stays while Wakaba itself looks elsewhere, or explains what is wrong.
    void addressOfAPageThatCannotBeReached_data()
    {
        QTest::addColumn<bool>("otherwise");
        QTest::newRow("another scheme answers") << true;
        QTest::newRow("nothing answers") << false;
    }
    void addressOfAPageThatCannotBeReached()
    {
        QFETCH(bool, otherwise);
        const Window browser(m_engine, m_server.address(u"strict.html"_s));
        QVERIFY(QTest::qWaitForWindowActive(browser.window));
        QTRY_COMPARE_WITH_TIMEOUT(browser.view->title(), u"Strict"_s, patience);
        QTRY_VERIFY(!browser.view->isLoading());
        PageServer closed;
        const QUrl unreachable = closed.address(u"missing"_s);
        closed.close();
        const QUrl other = m_server.address(u"dialogs.html"_s);
        QVERIFY(watchAddress(browser));
        browser.view->open(unreachable, otherwise ? other : QUrl());
        QTRY_VERIFY_WITH_TIMEOUT(!browser.view->isLoading(), patience);
        QCOMPARE(browser.view->isOwnPage(), !otherwise);
        QStringList expected{unreachable.toString()};
        if (otherwise)
            expected << other.toString();
        QCOMPARE(shownAddresses(), expected.join(u' '));
        QCOMPARE(browser.view->pendingAddress(), QString());
    }

    // The kid stays on a page that asked. The other address is given up then.
    void addressAfterStaying_data()
    {
        QTest::addColumn<QString>("instead");
        QTest::newRow("instead of leaving") << u"leaving"_s;
        QTest::newRow("instead of closing") << u"closing"_s;
        QTest::newRow("closing is taken back") << u"nothing asked"_s;
    }
    void addressAfterStaying()
    {
        QFETCH(QString, instead);
        const QString there = m_server.address(u"dialogs.html"_s).toString();
        const Window browser(m_engine, QUrl(there));
        QVERIFY(QTest::qWaitForWindowActive(browser.window));
        QTRY_COMPARE_WITH_TIMEOUT(browser.view->title(), u"Dialogs"_s, patience);
        QTRY_VERIFY(!browser.view->isLoading());
        run(browser.view,
            u"onbeforeunload = event => event.preventDefault();"
            "document.title = 'asks'"_s);
        QTRY_COMPARE(browser.view->title(), u"asks"_s);
        // The page only asks when the kid has used it.
        browser.click(browser.view);
        QTcpServer silent;
        QVERIFY(silent.listen(QHostAddress::LocalHost));
        const QString asked = u"http://127.0.0.1:%1/"_s.arg(silent.serverPort());
        QVERIFY(watchAddress(browser));
        browser.view->open(QUrl(asked));
        QTRY_COMPARE_WITH_TIMEOUT(browser.dialogs()->kind(), PageDialogs::Kind::Leave, patience);
        if (instead != u"leaving") {
            QVERIFY(browser.press(u"Leave"_s));
            QTRY_VERIFY(silent.hasPendingConnections());
        }
        if (instead == u"closing") {
            browser.window->close();
            QTRY_COMPARE_WITH_TIMEOUT(browser.dialogs()->kind(), PageDialogs::Kind::Close,
                                      patience);
        }
        QCOMPARE(shownAddresses(), asked);
        if (instead == u"nothing asked") {
            browser.view->askToClose(u"a round"_s);
            browser.view->stay();
        } else {
            QVERIFY(browser.press(u"Stay here"_s));
        }
        QTRY_VERIFY_WITH_TIMEOUT(!browser.view->isLoading(), patience);
        QCOMPARE(shownAddresses(), asked + u' ' + there);
        QCOMPARE(browser.view->title(), u"asks"_s);
        QVERIFY(browser.window->isVisible());
    }

    void picture()
    {
        const BareBrowser browser(m_engine, m_server.address(u"colors.html"_s));
        const auto check = [&](const QSize &size) {
            const double scale = browser.window->effectiveDevicePixelRatio();
            const int left = qRound(40 * scale);
            const int top = qRound(30 * scale);
            const int right = qRound(140 * scale) - 1;
            const int bottom = qRound(80 * scale) - 1;
            // The desktop may give a window that was just shown its first size again.
            const auto hasSize = [&] {
                if (browser.window->size() == size)
                    return true;
                browser.resize(size);
                return false;
            };
            QTRY_VERIFY_WITH_TIMEOUT(
                    hasSize() && pixel(browser, size.width() - 1, size.height() - 1) == blue,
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

    // As in every other browser on this computer. Sites open menus on pointing because of it.
    void pagesKnowWhatTheKidPointsWith()
    {
        const PointingDevices devices = PointingDevices::present();
        Window browser(m_engine, m_server.address(u"volcano.html"_s));
        QVERIFY(waitFor([&] { return browser.view->title() == u"Volcanoes"; }));
        run(browser.view,
            u"document.title = ['pointer: fine', 'hover: hover', 'any-pointer: fine',"
            "'any-hover: hover', 'any-pointer: coarse', 'pointer: none']"
            ".filter(query => matchMedia(`(${query})`).matches).join()"_s);
        QStringList expected;
        if (devices.mouse)
            expected << u"pointer: fine"_s << u"hover: hover"_s << u"any-pointer: fine"_s
                     << u"any-hover: hover"_s;
        if (devices.touch)
            expected << u"any-pointer: coarse"_s;
        QTRY_COMPARE_WITH_TIMEOUT(browser.view->title(), expected.join(u','), patience);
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
        const auto darkPixels = [&] {
            const QImage picture = browser->window->grabWindow();
            const double scale = browser->window->effectiveDevicePixelRatio();
            int dark = 0;
            for (int y = int(84 * scale); y < int(104 * scale); ++y) {
                for (int x = int(23 * scale); x < int(45 * scale); ++x)
                    dark += picture.pixelColor(x, y).lightness() < 100;
            }
            return dark;
        };
        // How many depends on the fonts of the computer.
        QTRY_VERIFY2(darkPixels() > 10, qPrintable(QString::number(darkPixels())));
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

    void inputMethodReplacesCommittedText()
    {
        const auto browser = openInputPage();
        QVERIFY(browser);
        QQuickItem *item = browser->window->activeFocusItem();
        click(*browser, {100, 110});
        QTRY_VERIFY(item->inputMethodQuery(Qt::ImEnabled).toBool());
        QInputMethodEvent event;
        event.setCommitString(u"ab"_s);
        QCoreApplication::sendEvent(item, &event);
        QTRY_VERIFY(m_server.said().contains(u"text ab"_s));
        event.setCommitString(u"X"_s, -1, 1);
        QCoreApplication::sendEvent(item, &event);
        QTRY_VERIFY(m_server.said().contains(u"text aX"_s));
        // CEF preserves the caret for an explicit replacement range.
        event.setCommitString({}, -1, 1);
        QCoreApplication::sendEvent(item, &event);
        QTRY_VERIFY(m_server.said().contains(u"text a"_s));
    }

    // A page can refuse what is committed. Its caret doesn't move then, and nothing is said
    // about it, but the keyboard has to go on.
    void inputMethodAfterRefusedText()
    {
        const auto browser = openInputPage();
        QVERIFY(browser);
        auto *view = browser->window->findChild<PageView *>();
        QVERIFY(view);
        QQuickItem *item = browser->window->activeFocusItem();
        click(*browser, {100, 110});
        QTRY_VERIFY(item->inputMethodQuery(Qt::ImEnabled).toBool());
        run(view, u"document.getElementById('text').maxLength = 2"_s);
        QInputMethodEvent event;
        event.setCommitString(u"ab"_s);
        QCoreApplication::sendEvent(item, &event);
        QTRY_VERIFY(m_server.said().contains(u"text ab"_s));
        event.setCommitString(u"c"_s);
        QCoreApplication::sendEvent(item, &event);
        reportInputState(view);
        QTRY_VERIFY(m_server.said().contains(u"state [\"ab\",2,2]"_s));
        event.setCommitString(u"X"_s, -1, 1);
        QCoreApplication::sendEvent(item, &event);
        QTRY_VERIFY2(m_server.said().contains(u"text aX"_s),
                     qPrintable(m_server.said().join(u"; "_s)));
    }

    // What waits for one field is not for the next.
    void inputMethodWaitsForItsFieldOnly()
    {
        const auto browser = openInputPage();
        QVERIFY(browser);
        auto *view = browser->window->findChild<PageView *>();
        QVERIFY(view);
        QQuickItem *item = browser->window->activeFocusItem();
        run(view,
            u"const other = document.createElement('textarea'); other.id = 'other';"
            "other.style = 'left: 20px; top: 270px; width: 200px; height: 70px';"
            "document.body.append(other);"
            "on('other', 'input', event => say('other ' + event.target.value));"
            "on('other', 'focus', () => say('other field'));"
            "document.getElementById('text').maxLength = 2; say('two fields')"_s);
        QTRY_VERIFY(m_server.said().contains(u"two fields"_s));
        click(*browser, {100, 110});
        QTRY_VERIFY(item->inputMethodQuery(Qt::ImEnabled).toBool());
        QInputMethodEvent event;
        event.setCommitString(u"ab"_s);
        QCoreApplication::sendEvent(item, &event);
        QTRY_VERIFY(m_server.said().contains(u"text ab"_s));
        event.setCommitString(u"c"_s);
        QCoreApplication::sendEvent(item, &event);
        event.setCommitString(u"X"_s, -1, 1);
        QCoreApplication::sendEvent(item, &event);
        click(*browser, {100, 300});
        QTRY_VERIFY(m_server.said().contains(u"other field"_s));
        event.setCommitString(u"Z"_s);
        QCoreApplication::sendEvent(item, &event);
        QTRY_VERIFY(!m_server.said().filter(u"other "_s).filter(u"Z"_s).isEmpty());
        QVERIFY2(m_server.said().contains(u"other Z"_s), qPrintable(m_server.said().join(u"; "_s)));
    }

    void inputMethodCompoundEdits_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QPoint>("selection");
        QTest::addColumn<QString>("previous");
        QTest::addColumn<int>("start");
        QTest::addColumn<int>("length");
        QTest::addColumn<QString>("commit");
        QTest::addColumn<QString>("preedit");
        QTest::newRow("reported selection")
                << u"abcd"_s << QPoint(1, 3) << QString() << -1 << 1 << u"X"_s << QString();
        QTest::newRow("before selection")
                << u"abcdefghij"_s << QPoint(4, 6) << QString() << -3 << 1 << u"X"_s << u"p"_s;
        QTest::newRow("after selection")
                << u"abcdefghij"_s << QPoint(4, 6) << QString() << 2 << 1 << u"X"_s << u"p"_s;
        QTest::newRow("across selection")
                << u"abcdefghij"_s << QPoint(4, 6) << QString() << -1 << 2 << u"X"_s << u"p"_s;
        QTest::newRow("touch after without preedit")
                << u"abcdefghij"_s << QPoint(4, 6) << QString() << 0 << 1 << u"X"_s << QString();
        QTest::newRow("caret") << u"abcdefghij"_s << QPoint(4, 4) << QString() << -1 << 1 << u"X"_s
                               << u"p"_s;
        QTest::newRow("surrogate before")
                << u"a😀bc😀de"_s << QPoint(3, 5) << QString() << -2 << 2 << u"X"_s << u"p"_s;
        QTest::newRow("surrogate after")
                << u"a😀bc😀de"_s << QPoint(1, 3) << QString() << 2 << 2 << u"X"_s << u"p"_s;
        QTest::newRow("deletion") << u"abcd"_s << QPoint(1, 3) << QString() << -1 << 1 << QString()
                                  << u"p"_s;
        QTest::newRow("across preedit")
                << u"abcd"_s << QPoint(2, 2) << u"にほん"_s << -1 << 2 << u"X"_s << u"p"_s;
        QTest::newRow("before preedit")
                << u"abcdef"_s << QPoint(3, 3) << u"に"_s << -2 << 1 << u"X"_s << u"p"_s;
        QTest::newRow("after preedit")
                << u"abcdef"_s << QPoint(3, 3) << u"に"_s << 1 << 1 << u"X"_s << u"p"_s;
    }

    void inputMethodCompoundEdits()
    {
        QFETCH(QString, text);
        QFETCH(QPoint, selection);
        QFETCH(QString, previous);
        QFETCH(int, start);
        QFETCH(int, length);
        QFETCH(QString, commit);
        QFETCH(QString, preedit);
        const auto browser = openInputPage();
        QVERIFY(browser);
        auto *view = browser->window->findChild<PageView *>();
        QVERIFY(view);
        auto *item = browser->window->activeFocusItem();
        click(*browser, {100, 110});
        QTRY_VERIFY(item->inputMethodQuery(Qt::ImEnabled).toBool());

        QQmlComponent component(qmlEngine(browser->window));
        component.setData("import QtQuick\nTextEdit {}", QUrl());
        std::unique_ptr<QObject> reference(component.create());
        QVERIFY2(reference, qPrintable(component.errorString()));
        reference->setProperty("text", text);
        QVERIFY(QMetaObject::invokeMethod(reference.get(), "select", Q_ARG(int, selection.x()),
                                          Q_ARG(int, selection.y())));
        const QString literal =
                QString::fromUtf8(QJsonDocument(QJsonArray{text}).toJson(QJsonDocument::Compact));
        run(view,
            u"{ const t = document.getElementById('text');"
            " t.value = %1[0]; t.focus(); t.setSelectionRange(%2, %3); }"_s.arg(literal)
                    .arg(selection.x())
                    .arg(selection.y()));
        reportInputState(view);
        const QString prepared = u"state "_s
                + QString::fromUtf8(QJsonDocument(QJsonArray{text, selection.x(), selection.y()})
                                            .toJson(QJsonDocument::Compact));
        QTRY_VERIFY(m_server.said().contains(prepared));
        if (!previous.isEmpty()) {
            QInputMethodEvent old(previous, {});
            QCoreApplication::sendEvent(reference.get(), &old);
            QCoreApplication::sendEvent(item, &old);
            QTRY_VERIFY(m_server.said().contains(u"composing "_s + previous));
            // The DOM composition event precedes CEF's range notification. Its
            // character rectangle is published only with that notification.
            QTRY_VERIFY(item->inputMethodQuery(Qt::ImCursorRectangle).toRectF().width() > 1);
        }
        QInputMethodEvent event(preedit, {});
        event.setCommitString(commit, start, length);
        QCoreApplication::sendEvent(reference.get(), &event);
        QCoreApplication::sendEvent(item, &event);
        const QString committed = reference->property("text").toString();
        const int position = reference->property("cursorPosition").toInt();
        QString visible = committed;
        visible.insert(position, preedit);
        QTRY_VERIFY2(m_server.said().contains(u"text "_s + visible),
                     qPrintable(m_server.said().join(u"; "_s)));
        reportInputState(view);
        const int caret = position + int(preedit.size());
        const QString expected = u"state "_s
                + QString::fromUtf8(QJsonDocument(QJsonArray{visible, caret, caret})
                                            .toJson(QJsonDocument::Compact));
        QTRY_VERIFY2(m_server.said().contains(expected), qPrintable(m_server.said().join(u"; "_s)));

        // The next edit must use the new collapsed caret, not CEF's old selection.
        QInputMethodEvent cancel;
        QCoreApplication::sendEvent(reference.get(), &cancel);
        QCoreApplication::sendEvent(item, &cancel);
        if (!preedit.isEmpty())
            QTRY_VERIFY(m_server.said().contains(u"text "_s + committed));
        QInputMethodEvent next;
        next.setCommitString(u"Z"_s);
        QCoreApplication::sendEvent(reference.get(), &next);
        QCoreApplication::sendEvent(item, &next);
        QTRY_VERIFY(m_server.said().contains(u"text "_s + reference->property("text").toString()));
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
        const BareBrowser browser(m_engine, m_server.address(u"cookies.html?first"_s));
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
        BareBrowser browser(m_engine, m_server.address(u"animation.html"_s));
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
        const BareBrowser browser(m_engine, m_server.address(u"colors.html"_s));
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
        const BareBrowser browser(m_engine, m_server.address(u"colors.html"_s));
        const auto *page = browser.window->findChild<PageView *>();
        QVERIFY(page);
        QTRY_COMPARE_WITH_TIMEOUT(pixel(browser, 479, 359), blue, 15000);
        for (int round = 0; round < 2; ++round) {
            // First comes Wakaba's page about it. Only when that stops, too, is there the
            // message of the window.
            for (const bool ownPage : {true, false}) {
                const QList<pid_t> processes = pageProcesses();
                QVERIFY(!processes.isEmpty());
                for (const pid_t process : processes)
                    kill(process, SIGKILL);
                QTRY_COMPARE(page->isOwnPage(), ownPage);
                // isOwnPage changes at load start. The next kill needs the
                // completed own-page load, not merely a renderer process from
                // some other page that happened to launch earlier.
                if (ownPage)
                    QTRY_VERIFY_WITH_TIMEOUT(!page->isLoading(), patience);
            }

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
        const BareBrowser browser(m_engine, m_server.address(u"refused.html"_s));
        QTRY_COMPARE_WITH_TIMEOUT(pixel(browser, 100, 155), QColor(0xff, 0xff, 0x00), 15000);
        click(browser, {30, 70});
        QTRY_VERIFY(m_server.requests().contains(u"/download "_s));
        click(browser, {60, 115});
        QTRY_VERIFY(m_server.said().contains(u"popup null"_s));
    }

    // Things Wakaba doesn't have yet.
    void refused()
    {
        const BareBrowser browser(m_engine, m_server.address(u"refused.html"_s));
        QTRY_VERIFY_WITH_TIMEOUT(m_server.said().contains(u"script popup null"_s), 15000);
        // A page takes no clicks before it was seen.
        const QColor yellow(0xff, 0xff, 0x00);
        QTRY_COMPARE_WITH_TIMEOUT(pixel(browser, 100, 155), yellow, 15000);

        click(browser, {60, 115});
        QTRY_VERIFY(m_server.said().contains(u"popup null"_s));
        click(browser, {30, 190}, Qt::ControlModifier);

        QTest::qWait(500);
        QVERIFY(!m_server.requests().contains(u"/colors.html "_s));
        QCOMPARE(QGuiApplication::topLevelWindows().size(), 1);
    }
};

WAKABA_BROWSER_TEST_MAIN(TestBrowserWindow)
#include "tst_browserwindow.moc"
