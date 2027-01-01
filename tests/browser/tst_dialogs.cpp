// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// What real pages ask, the menu of a page, and files for a site, in the real window.

#include "windowfortests.h"

#include "rowview.h"
#include "stylemodel.h"

#include <QClipboard>
#include <QMimeData>
#include <QPointer>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QWindow>

#include <algorithm>
#include <memory>

using namespace wakaba;
using namespace Qt::StringLiterals;
using Kind = PageDialogs::Kind;

class TestDialogs : public QObject
{
    Q_OBJECT

public:
    explicit TestDialogs(Engine &engine) : m_engine(engine) { }

private:
    Engine &m_engine;
    PageServer m_server;
    int m_prepared = 0;

    QString here() const { return u"127.0.0.1:%1"_s.arg(m_server.serverPort()); }
    QUrl elsewhere(const QString &page) const
    {
        QUrl address = m_server.address(page);
        address.setHost(u"localhost"_s);
        return address;
    }
    bool said(const QString &text, int timeout = patience) const
    {
        return waitFor([&] { return m_server.said().contains(text); }, timeout);
    }

    // Scripts and the mouse take different ways to the page, so neither waits for the other.
    bool prepare(const Window &window, const QString &script)
    {
        const QString done = u"done %1"_s.arg(++m_prepared);
        run(window.view, script + u"; say('%1')"_s.arg(done));
        return said(done);
    }
    // Clicks in the text field, so that the page counts as used and has the keyboard.
    bool use(const Window &window)
    {
        const QString used = u"used %1"_s.arg(++m_prepared);
        const QString drawn = u"drawn %1"_s.arg(m_prepared);
        runWhenDrawn(window.view, u"say('%1')"_s.arg(drawn));
        if (!said(drawn)
            || !prepare(window,
                        u"addEventListener('click', () => say('%1'), {once: true})"_s.arg(used)))
            return false;
        QTest::mouseClick(window.window, Qt::LeftButton, {}, window.place(150, 210));
        return said(used) && window.view->hasActiveFocus();
    }

    std::unique_ptr<Window> open(const QString &page = u"dialogs.html"_s,
                                 const QSize &size = {1200, 700})
    {
        auto window = std::make_unique<Window>(m_engine, m_server.address(page), size);
        if (!QTest::qWaitForWindowActive(window->window))
            return nullptr;
        // Others may ask before anything else can happen.
        if (page != u"dialogs.html")
            return window;
        const auto hasSource = [&] { return window->source() && window->source()->rowCount() > 5; };
        const bool isReady = QTest::qWaitFor(hasSource, patience) && said(u"ready"_s);
        return isReady ? std::move(window) : nullptr;
    }

private slots:
    void init() { m_server.clear(); }
    void cleanup() { QGuiApplication::clipboard()->clear(); }

    void message()
    {
        const auto window = open();
        QVERIFY(window);
        run(window->view, u"alert('Lava is\\nmelted <b>rock</b>'); say('went on')"_s);
        QTRY_COMPARE(window->dialogs()->kind(), Kind::Alert);
        QCOMPARE(window->dialogs()->site(), here());
        QVERIFY(window->itemWith("text", here() + u" says"_s));
        QVERIFY(window->itemWith("text", u"Lava is\nmelted <b>rock</b>"_s));
        QTest::qWait(300);
        QVERIFY(!m_server.said().contains(u"went on"_s));

        // Nothing is pointed at meanwhile, and the source is still there.
        QVERIFY(window->source()->rowCount() > 5);
        QVERIFY(window->press(u"OK"_s));
        QVERIFY(said(u"went on"_s));
        QCOMPARE(window->dialogs()->kind(), Kind::None);
    }

    void questions()
    {
        const auto window = open();
        QVERIFY(window);
        for (const auto &[button, answer] :
             {std::pair(u"OK"_s, u"true"_s), {u"Cancel"_s, u"false"_s}}) {
            run(window->view, u"say('answer ' + confirm('Hot?'))"_s);
            QTRY_COMPARE(window->dialogs()->kind(), Kind::Confirm);
            QVERIFY(window->press(button));
            QVERIFY(said(u"answer "_s + answer));
        }

        run(window->view, u"say('answer ' + prompt('Which?', 'Etna'))"_s);
        QTRY_COMPARE(window->dialogs()->kind(), Kind::Prompt);
        QQuickItem *field = window->itemWith("text", u"Etna"_s);
        QVERIFY(field);
        window->click(field);
        field->setProperty("text", u"Фудзи"_s);
        QVERIFY(window->press(u"OK"_s));
        QVERIFY(said(u"answer Фудзи"_s));

        run(window->view, u"say('answer ' + prompt('Which?'))"_s);
        QTRY_COMPARE(window->dialogs()->kind(), Kind::Prompt);
        QVERIFY(window->press(u"Cancel"_s));
        QVERIFY(said(u"answer null"_s));
    }

    // Typed in the page: the keyboard answers, and then goes on in the page.
    void keyboard()
    {
        const auto window = open();
        QVERIFY(window);
        QVERIFY(use(*window));
        run(window->view, u"say('answer ' + confirm('Hot?'))"_s);
        QTRY_VERIFY(window->itemWith("ready", true));
        QVERIFY(!window->view->hasActiveFocus());
        sendKey(*window, Qt::Key_Return, 36, u"\r"_s);
        QVERIFY(said(u"answer true"_s));
        QTRY_VERIFY(window->view->hasActiveFocus());
        sendKey(*window, Qt::Key_X, 53, u"x"_s);
        QTRY_VERIFY(std::ranges::any_of(m_server.said(),
                                        [](const QString &text) { return text.contains(u'x'); }));
    }

    // The one who asked is named, whatever the page around it is.
    void frames()
    {
        const auto window = open();
        QVERIFY(window);
        const auto addFrame = [&](const QString &setup) {
            run(window->view,
                u"(() => { const frame = document.createElement('iframe'); %1;"
                " document.body.append(frame); })()"_s.arg(setup));
        };
        addFrame(
                u"frame.srcdoc = '<script>alert(\"inner\"); parent.fetch(\"/say?inner\")</script>'"_s);
        QTRY_COMPARE(window->dialogs()->message(), u"inner"_s);
        QCOMPARE(window->dialogs()->site(), here());
        QVERIFY(window->press(u"OK"_s));
        QVERIFY(said(u"inner"_s));

        const auto answerTo = [&](const QString &site) {
            return QTest::qWaitFor([&] { return window->dialogs()->kind() == Kind::Confirm; },
                                   patience)
                    && window->dialogs()->site() == site && window->press(u"OK"_s);
        };
        const QString other = u"localhost:%1"_s.arg(m_server.serverPort());
        addFrame(u"frame.src = '%1'"_s.arg(elsewhere(u"asking.html"_s).toString()));
        QVERIFY(answerTo(other));
        QVERIFY(said(u"localhost went on true"_s));
        addFrame(u"frame.sandbox = 'allow-scripts allow-modals'; frame.src = '/asking.html'"_s);
        QVERIFY(answerTo(here()));
        QVERIFY(said(u"null went on true"_s));
        // A frame inside the one of the other site, filled by nobody knows whom.
        addFrame(u"frame.src = '%1'"_s.arg(elsewhere(u"asking.html?inner"_s).toString()));
        QTRY_COMPARE_WITH_TIMEOUT(window->dialogs()->message(), u"Who am I?"_s, patience);
        QVERIFY(window->itemWith("text", u"Something on this page says"_s));
        QVERIFY(window->press(u"OK"_s));
    }

    // The frame has a process of its own. The page around it goes on.
    void endlessMessagesOfAFrame()
    {
        const auto window = open();
        QVERIFY(window);
        const QString address = elsewhere(u"asking.html?endless"_s).toString();
        run(window->view,
            u"document.body.append(Object.assign(document.createElement('iframe'), {src: '%1'}))"_s
                    .arg(address));
        for (int i = 0; i < 2; ++i) {
            QTRY_COMPARE_WITH_TIMEOUT(window->dialogs()->kind(), Kind::Alert, patience);
            QVERIFY(window->press(i == 0 ? u"OK"_s : u"Stop these messages"_s));
        }
        run(window->view, u"say('alive')"_s);
        QVERIFY(said(u"alive"_s));
        QCOMPARE(window->dialogs()->kind(), Kind::None);
        m_server.clear();
        window->view->reload();
        QVERIFY(said(u"ready"_s));
        QCOMPARE(window->dialogs()->kind(), Kind::None);
    }

    // The page goes to another site: that one is named then.
    void nameAfterGoingElsewhere()
    {
        const auto window = open();
        QVERIFY(window);
        run(window->view, u"location.href = '%1'"_s.arg(elsewhere(u"asking.html"_s).toString()));
        QTRY_COMPARE_WITH_TIMEOUT(window->dialogs()->kind(), Kind::Confirm, patience);
        QCOMPARE(window->dialogs()->site(), u"localhost:%1"_s.arg(m_server.serverPort()));
        QVERIFY(window->press(u"OK"_s));
        QVERIFY(said(u"localhost went on true"_s));
    }

    void endlessMessages()
    {
        const auto window = open();
        QVERIFY(window);
        run(window->view, u"setTimeout(() => { for (;;) alert('again') })"_s);
        for (int i = 0; i < 3; ++i) {
            QTRY_COMPARE(window->dialogs()->kind(), Kind::Alert);
            QCOMPARE(window->dialogs()->canSilence(), i > 0);
            QVERIFY(window->press(u"OK"_s));
        }
        QTRY_COMPARE(window->dialogs()->kind(), Kind::Alert);
        QVERIFY(window->press(u"Stop these messages"_s));

        // The loop is ended, so the page works again. It still can't ask.
        run(window->view, u"say('alive ' + confirm('And now?'))"_s);
        QVERIFY(said(u"alive false"_s));
        QCOMPARE(window->dialogs()->kind(), Kind::None);

        // After a reload by the kid it can.
        m_server.clear();
        window->view->reload();
        QVERIFY(said(u"ready"_s));
        run(window->view, u"alert('hello again')"_s);
        QTRY_COMPARE(window->dialogs()->message(), u"hello again"_s);
        QVERIFY(!window->dialogs()->canSilence());
        QVERIFY(window->press(u"OK"_s));
    }

    // Loading itself doesn't make a page look like one that never asked.
    void messagesOverSeveralPages()
    {
        const auto window = open(u"nagging.html"_s);
        QVERIFY(window);
        for (int i = 0; i < 3; ++i) {
            QTRY_COMPARE_WITH_TIMEOUT(window->dialogs()->kind(), Kind::Alert, patience);
            QCOMPARE(window->dialogs()->canSilence(), i > 0);
            QVERIFY(i < 2 ? window->press(u"OK"_s) : window->press(u"Stop these messages"_s));
        }
        m_server.clear();
        QSignalSpy changed(window->dialogs(), &PageDialogs::changed);
        QTRY_VERIFY_WITH_TIMEOUT(m_server.said().count(u"nagging"_s) > 3, patience);
        QCOMPARE(window->dialogs()->kind(), Kind::None);
    }

    void reloadDuringEndlessMessages()
    {
        const auto window = open();
        QVERIFY(window);
        run(window->view, u"setTimeout(() => { for (;;) alert('again') })"_s);
        QTRY_COMPARE(window->dialogs()->kind(), Kind::Alert);
        m_server.clear();
        window->view->reload();
        QVERIFY(said(u"ready"_s));
        QCOMPARE(window->dialogs()->kind(), Kind::None);
    }

    void closeDuringEndlessMessages()
    {
        auto window = open();
        QVERIFY(window);
        run(window->view, u"setTimeout(() => { for (;;) alert('again') })"_s);
        QTRY_COMPARE(window->dialogs()->kind(), Kind::Alert);
        window->window->close();
        QTRY_VERIFY_WITH_TIMEOUT(window->isClosed(), patience);
    }

    void closing()
    {
        const auto window = open();
        QVERIFY(window);
        run(window->view,
            u"addEventListener('beforeunload', event => { alert('No!'); event.preventDefault(); })"_s);
        // The page needs to have been used, or it isn't asked.
        QVERIFY(use(*window));

        window->window->close();
        QTRY_COMPARE(window->dialogs()->kind(), Kind::Close);
        // Closing again while the question is there changes nothing.
        window->window->close();
        QVERIFY(window->press(u"Stay here"_s));
        QTest::qWait(500);
        QVERIFY(!window->isClosed());
        run(window->view, u"say('still here')"_s);
        QVERIFY(said(u"still here"_s));

        window->window->close();
        QTRY_COMPARE(window->dialogs()->kind(), Kind::Close);
        // However long the kid thinks about it.
        QTest::qWait(3500);
        QCOMPARE(window->dialogs()->kind(), Kind::Close);
        QVERIFY(window->press(u"Close"_s));
        QTRY_VERIFY_WITH_TIMEOUT(window->isClosed(), patience);
    }

    void leaving_data()
    {
        QTest::addColumn<QString>("script");
        QTest::addColumn<Kind>("kind");
        QTest::addColumn<QString>("button");

        QTest::newRow("link") << u"document.getElementById('link').click()"_s << Kind::Leave
                              << u"Leave"_s;
        QTest::newRow("reload") << QString() << Kind::Reload << u"Reload"_s;
    }

    void leaving()
    {
        QFETCH(QString, script);
        QFETCH(Kind, kind);
        QFETCH(QString, button);
        const auto window = open();
        QVERIFY(window);
        run(window->view, u"onbeforeunload = event => event.preventDefault()"_s);
        QVERIFY(use(*window));
        const auto leave = [&] {
            if (script.isEmpty())
                window->view->reload();
            else
                run(window->view, script);
        };
        leave();
        QTRY_COMPARE(window->dialogs()->kind(), kind);
        QVERIFY(window->press(u"Stay here"_s));
        run(window->view, u"say('still here ' + document.title)"_s);
        QVERIFY(said(u"still here Dialogs"_s));

        m_server.clear();
        leave();
        QTRY_COMPARE(window->dialogs()->kind(), kind);
        QVERIFY(window->press(button));
        QTRY_VERIFY_WITH_TIMEOUT(
                !m_server.requests().isEmpty() || m_server.said().contains(u"ready"_s), patience);
    }

    // Another page takes its place while it is asked whether it may be closed, so that one
    // never answers.
    void closingWhileLeaving_data()
    {
        QTest::addColumn<bool>("askedToClose");

        QTest::newRow("window closes") << true;
        QTest::newRow("view goes away") << false;
    }

    void closingWhileLeaving()
    {
        QFETCH(bool, askedToClose);
        auto window = open();
        QVERIFY(window);
        // Busy from shortly after the answer until the other page is waiting to be shown.
        run(window->view, uR"(onbeforeunload = event => {
            event.preventDefault();
            setTimeout(() => { for (const end = Date.now() + 900; Date.now() < end;); }, 30);
        })"_s);
        QVERIFY(use(*window));
        run(window->view, u"document.getElementById('link').click()"_s);
        QTRY_COMPARE(window->dialogs()->kind(), Kind::Leave);
        m_server.clear();
        QVERIFY(window->press(u"Leave"_s));
        QTRY_VERIFY(!m_server.requests().isEmpty());
        QTest::qWait(300);
        if (askedToClose) {
            window->window->close();
            QTRY_VERIFY_WITH_TIMEOUT(window->isClosed(), patience);
        }
        window.reset();
        // Alloy keeps one empty process ready for the next page.
        QTRY_VERIFY_WITH_TIMEOUT(pageProcesses().size() <= 1, patience);
    }

    // A page nobody looks at waits with its question and disturbs nothing.
    void hiddenPage()
    {
        const Window window(m_engine, m_server.address(u"dialogs.html"_s), {600, 500},
                            QUrl(u"qrc:/TwoPages.qml"_s));
        auto *first = window.window->property("first").value<PageView *>();
        QVERIFY(first);
        QVERIFY(QTest::qWaitForWindowActive(window.window));
        QTRY_COMPARE_WITH_TIMEOUT(m_server.said().count(u"ready"_s), 2, patience);
        QVERIFY(use(window));

        run(first, u"alert('psst'); say('hidden went on')"_s);
        QTRY_COMPARE(first->dialogs()->kind(), Kind::Alert);
        QCOMPARE(window.dialogs()->kind(), Kind::None);
        QVERIFY(window.view->hasActiveFocus());
        QVERIFY(!window.itemWith("text", u"psst"_s));
        run(window.view, u"say('shown works')"_s);
        QVERIFY(said(u"shown works"_s));
        QVERIFY(!m_server.said().contains(u"hidden went on"_s));

        window.window->setProperty("firstShown", true);
        QTRY_VERIFY(window.itemWith("text", u"psst"_s));
        QVERIFY(window.press(u"OK"_s));
        QVERIFY(said(u"hidden went on"_s));
    }

    // The number goes on under the mouse, and the page gets the last one.
    void messageWhileANumberIsDragged()
    {
        const auto window = open();
        QVERIFY(window);
        window->moveOnPage(60, 40);
        QTRY_COMPARE(window->pointedText(), u"<h1>Lava</h1>"_s);
        QTRY_VERIFY(window->itemWith("label", u"Drag font size"_s));
        QTest::qWait(500);
        QQuickItem *number = window->itemWith("label", u"Drag font size"_s);
        const QPoint start = number->mapToScene(number->boundingRect().center()).toPoint();
        QTest::mousePress(window->window, Qt::LeftButton, {}, start);
        QTest::mouseMove(window->window, start + QPoint(3, 0));
        QTRY_COMPARE(number->property("value").toDouble(), 31.0);

        run(window->view, u"alert('Look here!'); say('went on')"_s);
        QTRY_COMPARE(window->dialogs()->kind(), Kind::Alert);
        const QPointer<QQuickItem> stillThere(number);
        for (int x = 4; x <= 12; ++x)
            QTest::mouseMove(window->window, start + QPoint(x, 0));
        QVERIFY(stillThere);
        QCOMPARE(number->property("value").toDouble(), 40.0);
        QTest::mouseRelease(window->window, Qt::LeftButton, {}, start + QPoint(12, 0));

        QVERIFY(window->press(u"OK"_s));
        QVERIFY(said(u"went on"_s));
        const auto size = [&] {
            m_server.clear();
            run(window->view,
                u"say('size ' + getComputedStyle(document.querySelector('h1')).fontSize)"_s);
            return said(u"size 40px"_s, 500);
        };
        QTRY_VERIFY(size());
    }

    void showInSource()
    {
        const auto window = open();
        QVERIFY(window);
        QVERIFY(window->openMenu(60, 40));
        QVERIFY(!window->menuEntry(u"Copy link"_s));
        QVERIFY(!window->menuEntry(u"Paste"_s));
        // The mouse is somewhere else by the time it is chosen.
        QVERIFY(window->choose(u"Show in source"_s));
        QTRY_COMPARE(window->pointedText(), u"<h1>Lava</h1>"_s);
        // The mouse stays where the menu was, and now something else is under it.
        QTest::qWait(1500);
        QCOMPARE(window->pointedText(), u"<h1>Lava</h1>"_s);

        // On the way to the source it crosses other elements.
        for (int y = 60; y < 230; y += 10)
            QTest::mouseMove(window->window, window->place(60 + y / 4, y));
        QTest::qWait(200);
        QCOMPARE(window->pointedText(), u"<h1>Lava</h1>"_s);
        // A mouse that rests somewhere means that.
        window->moveOnPage(60, 90);
        QTRY_VERIFY(window->pointedText().contains(u"id=\"link\""_s)
                    || window->pointedText().contains(u">link<"_s));
    }

    // The mouse crosses another element, then the user chooses the heading. The page is busy
    // and tells about the mouse only afterwards.
    void lateMouse_data()
    {
        QTest::addColumn<QString>("choice");
        for (const char *choice : {"menu", "line", "number"})
            QTest::newRow(choice) << QString::fromLatin1(choice);
    }

    void lateMouse()
    {
        QFETCH(QString, choice);
        const auto window = open();
        QVERIFY(window);
        window->moveOnPage(60, 40);
        QTRY_COMPARE(window->pointedText(), u"<h1>Lava</h1>"_s);
        QTRY_VERIFY(window->itemWith("label", u"Drag font size"_s));
        const int heading = window->live()->pointedNode();
        if (choice == u"menu")
            QVERIFY(window->openMenu(60, 40));
        QQuickItem *line = window->itemWith("nodeId", heading);
        QVERIFY(line);
        QPointer<QQuickItem> number(window->itemWith("label", u"Drag font size"_s));

        const QString work =
                u"for (const end = performance.now() + 1500; performance.now() < end;);"
                " say('free')"_s;
        if (choice == u"menu") {
            // Below the menu the page hears nothing of the mouse until something is chosen.
            run(window->view, work);
            window->moveOnPage(60, 90);
        } else {
            QVERIFY(prepare(*window,
                            u"addEventListener('pointermove', () => { say('heard'); %1 },"
                            " { once: true })"_s.arg(work)));
            window->moveOnPage(60, 90);
            QVERIFY(said(u"heard"_s));
        }
        QList<int> others;
        if (choice == u"menu") {
            QVERIFY(window->choose(u"Show in source"_s));
        } else if (choice == u"line") {
            window->click(line);
        } else {
            // On a machine that is held up the page can be further already.
            QVERIFY(number);
            const QPoint place = number->mapToScene(number->boundingRect().center()).toPoint();
            QTest::mousePress(window->window, Qt::LeftButton, {}, place);
        }
        QVERIFY(!m_server.said().contains(u"free"_s));
        QCOMPARE(window->live()->pointedNode(), heading);
        connect(window->live(), &LivePage::pointedNodeChanged, this,
                [&] { others << window->live()->pointedNode(); });
        QVERIFY(said(u"free"_s));
        // Also when the mouse stays where it is, as long as it likes.
        QTest::qWait(1500);
        QCOMPARE(others, QList<int>());
        QCOMPARE(window->live()->pointedNode(), heading);
        if (choice == u"number") {
            // It is still the same drag.
            QVERIFY(number);
            const QPoint place = number->mapToScene(number->boundingRect().center()).toPoint();
            QTest::mouseMove(window->window, place + QPoint(12, 0));
            QTest::mouseRelease(window->window, Qt::LeftButton, {}, place + QPoint(12, 0));
            QTRY_COMPARE(window->pointedText(), u"<h1 style=\"font-size: 40px;\">Lava</h1>"_s);
        }
        disconnect(window->live(), nullptr, this, nullptr);
        // And then it counts again.
        window->moveOnPage(62, 92);
        QTRY_VERIFY(window->live()->pointedNode() != heading);
    }

    // On the way to the source the page doesn't hear of the mouse. When the user has chosen a
    // line meanwhile, it doesn't hear afterwards where the mouse was before.
    void movementFromBeforeAChoice()
    {
        const auto window = open();
        QVERIFY(window);
        QVERIFY(window->openMenu(60, 40));
        QVERIFY(window->choose(u"Show in source"_s));
        QTRY_COMPARE(window->pointedText(), u"<h1>Lava</h1>"_s);
        const int heading = window->live()->pointedNode();
        QTRY_VERIFY(shownOwner(window->window)->property("goingToSource").toBool());
        window->moveOnPage(60, 90);
        QVERIFY(window->view->isMouseHeld());

        window->live()->pointFromSource(heading);
        QTRY_VERIFY(!window->view->isMouseHeld());
        QVERIFY(prepare(*window, u""_s));
        QTest::qWait(500);
        QCOMPARE(window->live()->pointedNode(), heading);
        window->moveOnPage(64, 94);
        QTRY_VERIFY(window->live()->pointedNode() != heading);
    }

    void showInClosedSource_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("closed") << QSize(1200, 700);
        // There, the source takes the place of the page.
        QTest::newRow("narrow window") << QSize(690, 600);
    }
    void showInClosedSource()
    {
        QFETCH(QSize, size);
        const auto window = open(u"dialogs.html"_s, size);
        QVERIFY(window);
        QQuickItem *list = findItem(window->window->contentItem(), [](QQuickItem *item) {
            return item->objectName() == u"sourceLines"_s;
        });
        if (list) {
            QVERIFY(closeSource(window->window));
            QTRY_VERIFY(!list->isVisible());
        }
        const auto lines = [&] {
            return findItem(window->window->contentItem(), [](QQuickItem *item) {
                return item->objectName() == u"sourceLines"_s;
            });
        };
        QVERIFY(!lines());

        QVERIFY(window->openMenu(60, 310));
        QVERIFY(window->choose(u"Show in source"_s));
        QTRY_COMPARE(window->pointedText(), u"<p>basalt</p>"_s);
        QTRY_VERIFY(lines());
        QCOMPARE(window->view->isVisible(), size.width() > 1000);
        // Its line can be seen, and stays so when the CSS has come.
        const int row = window->source()->firstRow(window->live()->pointedNode());
        const auto isInView = [&] {
            const QQuickItem *line = lines()->findChild<RowView *>()->itemAt(row);
            if (!line)
                return false;
            const double top = line->y() - lines()->property("contentY").toDouble();
            return top >= 0 && top + line->height() <= lines()->height();
        };
        QTRY_VERIFY(isInView());
        QTRY_VERIFY(window->itemWith("label", u"Drag font size"_s));
        window->window->grabWindow();
        QTRY_VERIFY(isInView());
        QCOMPARE(window->pointedText(), u"<p>basalt</p>"_s);
    }

    // Nobody would see it behind the source.
    void questionInNarrowWindow()
    {
        const auto window = open(u"dialogs.html"_s, {690, 600});
        QVERIFY(window);
        QVERIFY(openSource(window->window));
        QTRY_VERIFY(!window->view->isVisible());
        run(window->view, u"say('answer ' + confirm('Hot?'))"_s);
        QTRY_VERIFY(window->itemWith("text", u"Hot?"_s));
        QVERIFY(window->view->isVisible());
        QVERIFY(window->press(u"OK"_s));
        QVERIFY(said(u"answer true"_s));
    }

    // Its lines were behind a fold.
    void showWrapperInSource()
    {
        const auto window = open();
        QVERIFY(window);
        const auto rowsWith = [&](const QString &text) {
            return std::ranges::count_if(window->source()->rows(), [&](const SourceRow &row) {
                return sourceText({row}).contains(text);
            });
        };
        const int before = window->source()->rowCount();
        QVERIFY(window->openMenu(180, 350));
        QVERIFY(window->choose(u"Show in source"_s));
        QTRY_VERIFY(window->pointedText().startsWith(u"<div"_s)
                    || window->pointedText().contains(u"div"_s));
        QTRY_VERIFY(window->source()->rowCount() > before);
        QVERIFY(rowsWith(u"basalt"_s) == 1);
    }

    void menuOfALink()
    {
        const auto window = open();
        QVERIFY(window);
        QVERIFY(window->openMenu(60, 90));
        const QString link = m_server.address({}).toString() + u"colors.html?from=link"_s;
        QCOMPARE(window->view->target()->link().toString(), link);
        QVERIFY(window->choose(u"Copy link"_s));
        QCOMPARE(QGuiApplication::clipboard()->text(), link);
    }

    void menuOfAPicture()
    {
        const auto window = open();
        QVERIFY(window);
        QVERIFY(window->openMenu(50, 150));
        QVERIFY(window->choose(u"Copy picture"_s));
        const auto copied = [] {
            const QMimeData *content = QGuiApplication::clipboard()->mimeData();
            return content ? QImage::fromData(content->data(u"image/png"_s)) : QImage();
        };
        QTRY_VERIFY_WITH_TIMEOUT(!copied().isNull(), patience);
        QCOMPARE(copied().size(), QSize(60, 40));
        QVERIFY(copied().pixelColor(30, 20).red() > 180);
    }

    void copyFromTheMenu()
    {
        const auto window = open();
        QVERIFY(window);
        QVERIFY(use(*window));
        QVERIFY(prepare(*window, u"document.getElementById('text').select()"_s));
        QGuiApplication::clipboard()->setText(u"nothing"_s);
        QVERIFY(window->openMenu(50, 210));
        QVERIFY(window->choose(u"Copy"_s));
        QTRY_COMPARE(QGuiApplication::clipboard()->text(), u"obsidian"_s);
    }

    void pasteFromTheMenu()
    {
        const auto window = open();
        QVERIFY(window);
        QVERIFY(use(*window));
        QVERIFY(prepare(*window, u"document.getElementById('text').value = ''"_s));
        QGuiApplication::clipboard()->setText(u"пемза"_s);
        QTest::qWait(300);
        QVERIFY(window->openMenu(50, 210));
        QVERIFY(!window->menuEntry(u"Copy"_s));
        QVERIFY(window->choose(u"Paste"_s));
        QVERIFY(said(u"text пемза"_s));
    }

    void menuGoesWithThePage()
    {
        const auto window = open();
        QVERIFY(window);
        QVERIFY(window->openMenu(60, 90));
        run(window->view, u"location.href = '/colors.html'"_s);
        QTRY_VERIFY_WITH_TIMEOUT(!window->view->target()->isActive(), patience);
        QTRY_VERIFY(!window->menuEntry(u"Reload"_s));
        QVERIFY(!window->view->target()->hasLink());
    }

    void scopedQuickDialogsRestoresAttribute_data()
    {
        QTest::addColumn<bool>("wasSet");
        QTest::newRow("native-allowed") << false;
        QTest::newRow("quick-already-required") << true;
    }
    void scopedQuickDialogsRestoresAttribute()
    {
        QFETCH(bool, wasSet);
        const bool original = QCoreApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
        const auto restore = qScopeGuard([original] {
            QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, original);
        });
        QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, wasSet);
        {
            const ScopedQuickDialogs quickDialogs;
            QVERIFY(QCoreApplication::testAttribute(Qt::AA_DontUseNativeDialogs));
        }
        QCOMPARE(QCoreApplication::testAttribute(Qt::AA_DontUseNativeDialogs), wasSet);
    }

    void files()
    {
        const ScopedQuickDialogs quickDialogs;
        QTemporaryDir folder;
        QStringList paths;
        for (const QString &name : {u"etna.png"_s, u"фудзи.PNG"_s}) {
            QFile file(folder.filePath(name));
            QVERIFY(file.open(QIODevice::WriteOnly));
            paths << file.fileName();
        }
        const auto window = open();
        QVERIFY(window);
        FileRequest *request = window->view->files();
        const auto askForFiles = [&](const QString &setup) {
            if (!prepare(*window, u"document.getElementById('file').%1"_s.arg(setup)))
                return false;
            QTest::mouseClick(window->window, Qt::LeftButton, {}, window->place(60, 265));
            return QTest::qWaitFor([&] { return request->kind() != FileRequest::Kind::None; },
                                   patience);
        };
        const auto hasDialog = [&](const QString &name) { return window->object(name) != nullptr; };

        QVERIFY(askForFiles(u"accept = 'image/png'"_s));
        QCOMPARE(request->kind(), FileRequest::Kind::File);
        QCOMPARE(request->patterns(), QStringList({u"*.png"_s, u"*.PNG"_s}));
        QTRY_VERIFY(hasDialog(u"fileDialog"_s));
        const QPointer<QObject> firstDialog = window->object(u"fileDialog"_s);
        QuickDialogSurface surface;
        QTRY_VERIFY((surface = QuickDialogSurface::find(window->window, "QQuickFileDialogImpl"))
                            .shown());
        request->choose({QUrl::fromLocalFile(paths.first())});
        QVERIFY(said(u"files etna.png"_s));
        QTRY_VERIFY(!hasDialog(u"fileDialog"_s));
        QTRY_VERIFY(firstDialog.isNull());
        QTRY_VERIFY(surface.retired());

        QVERIFY(askForFiles(u"multiple = true"_s));
        QCOMPARE(request->kind(), FileRequest::Kind::Files);
        QTRY_VERIFY(hasDialog(u"fileDialog"_s));
        // The captured wrapper cannot deliver an answer to this new request.
        QVERIFY(firstDialog.isNull());
        QTRY_VERIFY((surface = QuickDialogSurface::find(window->window, "QQuickFileDialogImpl"))
                            .shown());
        request->choose({QUrl::fromLocalFile(paths[0]), QUrl::fromLocalFile(paths[1])});
        QVERIFY(said(u"files etna.png,фудзи.PNG"_s));
        QTRY_VERIFY(!hasDialog(u"fileDialog"_s));
        QTRY_VERIFY(surface.retired());

        QVERIFY(askForFiles(u"removeAttribute('accept')"_s));
        QCOMPARE(request->patterns(), QStringList());
        QTRY_VERIFY(hasDialog(u"fileDialog"_s));
        QTRY_VERIFY((surface = QuickDialogSurface::find(window->window, "QQuickFileDialogImpl"))
                            .shown());
        request->cancel();
        QVERIFY(said(u"no files"_s));
        QTRY_VERIFY(!hasDialog(u"fileDialog"_s));
        QTRY_VERIFY(surface.retired());

        // A live accepted response still answers the page through the guarded handler.
        QVERIFY(askForFiles(u"multiple = false; document.getElementById('file').value = ''"_s));
        QTRY_VERIFY(hasDialog(u"fileDialog"_s));
        QTRY_VERIFY((surface = QuickDialogSurface::find(window->window, "QQuickFileDialogImpl"))
                            .shown());
        QObject *accepted = window->object(u"fileDialog"_s);
        QVERIFY(accepted->setProperty("selectedFile", QUrl::fromLocalFile(paths.first())));
        QVERIFY(accepted->property("selectedFiles")
                        .value<QList<QUrl>>()
                        .contains(QUrl::fromLocalFile(paths.first())));
        QVERIFY(QMetaObject::invokeMethod(accepted, "accepted"));
        QTRY_COMPARE(request->kind(), FileRequest::Kind::None);
        QTRY_COMPARE(m_server.said().count(u"files etna.png"_s), 2);
        QTRY_VERIFY(!hasDialog(u"fileDialog"_s));
        QTRY_VERIFY(surface.retired());

        // A page that goes away takes its wish along.
        QVERIFY(askForFiles(u"multiple = false"_s));
        QTRY_VERIFY(hasDialog(u"fileDialog"_s));
        QTRY_VERIFY((surface = QuickDialogSurface::find(window->window, "QQuickFileDialogImpl"))
                            .shown());
        window->view->reload();
        QTRY_COMPARE(request->kind(), FileRequest::Kind::None);
        QTRY_VERIFY(!hasDialog(u"fileDialog"_s));
        QTRY_VERIFY(surface.retired());
    }

    // Alloy can't take a folder yet; the page hears that none was chosen.
    void noFolder()
    {
        const auto window = open();
        QVERIFY(window);
        QVERIFY(prepare(*window, u"document.getElementById('file').webkitdirectory = true"_s));
        QTest::mouseClick(window->window, Qt::LeftButton, {}, window->place(60, 265));
        QVERIFY(said(u"no files"_s));
        QCOMPARE(window->view->files()->kind(), FileRequest::Kind::None);
    }
};

WAKABA_BROWSER_TEST_MAIN(TestDialogs)

#include "tst_dialogs.moc"
