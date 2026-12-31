// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// The page library against a real browser. Everything else about it is tested with a
// scripted transport; this shows that a browser really behaves the way the script says,
// and it is the only test of pagewatcher.js.
//
// Needs WAKABA_TEST_CHROMIUM, the path of a headless Chromium. Skipped without it.

#include "chromium.h"

#include "csscolor.h"
#include "domtree.h"
#include "editsteps.h"
#include "pageinspector.h"
#include "pointing.h"
#include "stylemodel.h"

#include <QJsonArray>
#include <QSignalSpy>
#include <QTest>
#include <QUrl>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>

using namespace wakaba;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

class TestRealPage : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<Chromium> m_browser;
    std::unique_ptr<PageInspector> m_inspector;
    std::unique_ptr<EditSteps> m_steps;
    std::unique_ptr<StyleModel> m_styles;
    std::unique_ptr<DomTree> m_tree;
    QTemporaryDir m_pages;

    static constexpr auto Volcano = R"(<!doctype html><title>Volcano</title><style>
        body { margin: 0; height: 3000px }
        h1 { position: absolute; left: 40px; top: 40px; width: 600px; height: 120px; margin: 0;
             font-size: 48px; color: #263653 }
        p { position: absolute; left: 40px; top: 200px; width: 300px; height: 100px; margin: 0;
            padding: 10px 20px; border-radius: 8px; background: rgb(255 0 0 / 50%) }
        </style><h1>How volcanoes form</h1><p>Deep down it is hot.</p>)";

    QString write(const QString &name, const QString &html)
    {
        QFile file(m_pages.filePath(name));
        if (!file.open(QIODevice::WriteOnly) || file.write(html.toUtf8()) < 0)
            qFatal("can't write a test page");
        return QUrl::fromLocalFile(file.fileName()).toString();
    }
    void show(const QString &html)
    {
        // Setup and navigation use separate protocol sessions. Let the watcher
        // finish installing before a child frame can navigate past that setup.
        if (m_inspector)
            QTRY_VERIFY(world() != 0);
        m_browser->open(write(u"page.html"_s, html));
    }

    void startCode()
    {
        m_inspector = std::make_unique<PageInspector>(&m_browser->transport);
        m_steps = std::make_unique<EditSteps>([](int) { return true; });
        m_styles = std::make_unique<StyleModel>(m_inspector.get(), m_steps.get());
        m_tree = std::make_unique<DomTree>();
        connect(m_inspector.get(), &PageInspector::documentRead, m_tree.get(),
                &DomTree::setDocument);
        connect(m_inspector.get(), &PageInspector::domEvent, m_tree.get(), &DomTree::handleEvent);
        m_inspector->start();
    }

    int rowOf(const QString &property) const
    {
        for (int row = 0; row < m_styles->rowCount(); ++row) {
            if (value(row, StyleModel::PropertyRole) == property)
                return row;
        }
        return -1;
    }
    QString value(int row, StyleModel::Role role = StyleModel::ValueRole) const
    {
        return m_styles->data(m_styles->index(row), role).toString();
    }
    QString value(const QString &property, StyleModel::Role role = StyleModel::ValueRole) const
    {
        return value(rowOf(property), role);
    }
    QString outerHtml(const QString &selector)
    {
        return m_browser->run(u"document.querySelector('%1').outerHTML"_s.arg(selector)).toString();
    }
    QRectF realBox(const QString &selector)
    {
        const QJsonArray box =
                m_browser
                        ->run(u"(b => [b.x, b.y, b.width, b.height])"
                              "(document.querySelector('%1').getBoundingClientRect())"_s.arg(
                                      selector))
                        .toArray();
        return {box[0].toDouble(), box[1].toDouble(), box[2].toDouble(), box[3].toDouble()};
    }
    int reportCount() const
    {
        int count = 0;
        for (const QJsonObject &message : std::as_const(m_browser->transport.received))
            count += message.value("method"_L1) == "Runtime.bindingCalled"_L1;
        return count;
    }
    // The first node with this name, or 0.
    int nodeNamed(const QString &name) const
    {
        QList<int> waiting{m_tree->document()};
        while (!waiting.isEmpty()) {
            const DomNode *node = m_tree->node(waiting.takeLast());
            if (!node)
                continue;
            if (node->name.compare(name, Qt::CaseInsensitive) == 0)
                return node->id;
            std::copy(node->children.crbegin(), node->children.crend(),
                      std::back_inserter(waiting));
        }
        return 0;
    }
    // Shows a page and returns what finds the node ids in it by their names.
    std::function<int(const QString &name)> showAndFind(const QString &html)
    {
        show(html);
        // The page may be read before all of it is there; the rest comes bit by bit.
        [&] {
            QTRY_COMPARE(m_browser->run(u"document.readyState"_s).toString(), u"complete"_s);
            QTRY_VERIFY(nodeNamed(u"body"_s) != 0
                        && !m_tree->node(nodeNamed(u"body"_s))->children.isEmpty());
        }();
        return [this](const QString &name) { return nodeNamed(name); };
    }
    // Whether the page heard of a choice since the list of messages was cleared.
    bool wasToldToWatch() const
    {
        return std::ranges::any_of(m_browser->transport.sent, [](const QJsonObject &message) {
            return message["params"_L1]["functionDeclaration"_L1].toString().contains(
                    "wakaba.watch"_L1);
        });
    }
    // The watcher's own world in the page that is shown.
    int world() const
    {
        int id = 0;
        for (const QJsonObject &message : std::as_const(m_browser->transport.received)) {
            if (message.value("method"_L1) == "Runtime.bindingCalled"_L1)
                id = message["params"_L1]["executionContextId"_L1].toInt();
        }
        return id;
    }
    QJsonValue inWatcher(const QString &script)
    {
        return m_browser
                ->call(u"Runtime.evaluate"_s,
                       {{u"contextId"_s, world()},
                        {u"expression"_s, script},
                        {u"returnByValue"_s, true}})
                .value("result"_L1)
                .toObject()
                .value("value"_L1);
    }
    void waitForFrames(int count)
    {
        m_browser->run(u"new Promise(done => { let left = %1; const tick = () =>"
                       " left-- ? requestAnimationFrame(tick) : done(); tick(); })"_s.arg(count));
    }
    // Until the page has done everything that the inspector sent so far, in this order.
    void waitForInspector()
    {
        bool isDone = false;
        const QObject asking;
        m_inspector->client()->request(u"Runtime.evaluate"_s, {{u"expression"_s, u"0"_s}}, &asking,
                                       [&](const ProtocolReply &reply) { isDone = reply.ok(); });
        QTRY_VERIFY(isDone);
    }
    // Longer than the mouse has to stay on something until that counts.
    void waitToSettle()
    {
        QTest::qWait(2 * pointing::settleAfter);
        waitForFrames(3);
    }
    void showEnteredFrame(bool readable = true)
    {
        if (!m_inspector)
            startCode();
        const QString inside =
                u"<style>body {margin:0} em,b {position:absolute;width:60px;height:40px}"
                "em {left:20px;top:30px} b {left:120px;top:90px}</style>"
                "<em>inside</em><b>later</b>"_s;
        const QString source = readable ? u"srcdoc=\"%1\""_s.arg(inside)
                                        : u"src=\"data:text/html,%1\""_s.arg(QString::fromLatin1(
                                                  QUrl::toPercentEncoding(inside)));
        const auto find =
                showAndFind(u"<!doctype html><style>body {margin:0} iframe {position:absolute;"
                            "left:100px;top:100px;width:200px;height:150px;border:0;"
                            "transform:scale(2);transform-origin:0 0}</style>"
                            "<iframe %1></iframe>"_s.arg(source));
        QTRY_VERIFY(world() != 0);
        m_inspector->setEntered(find(u"IFRAME"_s), true);
        if (readable)
            QTRY_COMPARE(inWatcher(u"wakaba.at(200, 200)?.tagName"_s).toString(), u"EM"_s);
    }

private slots:
    void init()
    {
        const QString program = qEnvironmentVariable("WAKABA_TEST_CHROMIUM");
        if (program.isEmpty())
            QSKIP("WAKABA_TEST_CHROMIUM is not set");
        m_browser = std::make_unique<Chromium>(program);
        QVERIFY(m_browser->isUsable());
    }

    void cleanup()
    {
        if (m_browser) {
            for (const QJsonObject &message : std::as_const(m_browser->transport.sent))
                QVERIFY(!message.value("method"_L1).toString().startsWith("Network."_L1));
        }
        m_styles.reset();
        m_inspector.reset();
        m_browser.reset();
    }

    void pointedElement()
    {
        startCode();
        show(Volcano);
        m_browser->moveMouse(60, 60);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        QCOMPARE(m_inspector->box(), QRectF(40, 40, 600, 120));
        QCOMPARE(m_styles->rowCount(), 4);
        QCOMPARE(value(u"font-size"_s), u"48px"_s);
        QCOMPARE(value(u"color"_s), u"#263653"_s);
        QCOMPARE(value(u"background-color"_s), u"transparent"_s);
        QCOMPARE(value(u"width"_s), u"600px"_s);

        m_browser->moveMouse(60, 220);
        QTRY_COMPARE(m_styles->label(), u"p"_s);
        QCOMPARE(m_inspector->box(), realBox(u"p"_s));
        QCOMPARE(value(u"padding"_s), u"10px 20px"_s);
        QCOMPARE(value(u"border-radius"_s), u"8px"_s);
        QCOMPARE(value(u"background-color"_s), u"#FF000080"_s);
    }

    void nativeRootAccess()
    {
        // Exercise the actual access helpers with ordinary roots, without a hanging page.
        QFile source(u":/wakaba/page/pagewatcher.js"_s);
        QVERIFY(source.open(QIODevice::ReadOnly));
        const QString script = QString::fromUtf8(source.readAll());
        const qsizetype begin = script.indexOf(u"    const getter =");
        const qsizetype end = script.indexOf(u"    if (window !== window.top)");
        QVERIFY(begin >= 0 && end > begin);
        const QString helpers = script.mid(begin, end - begin);
        const QString check = u"(() => { %1"
                " const element = document.createElement('div');"
                " const shadow = element.attachShadow({mode: 'open'});"
                " return hostOf(document) === null"
                " && hostOf(document.createDocumentFragment()) === null"
                " && hostOf(shadow) === element"
                " && documentElement(document) === document.documentElement"
                " && bodyOf(document) === document.body"
                " && defaultView(document) === window; })()"_s.arg(helpers);
        QCOMPARE(m_browser->run(check).toBool(), true);
    }

    void automaticSizesAreNotShown()
    {
        startCode();
        show(u"<style>* { margin: 0 } main { width: 300px; margin: 0 auto }"
             " div { margin: 20px auto; width: 50% }</style>"
             "<main>centered</main><div>half</div><p>plain</p><span>inline</span>"_s);
        const auto pointAt = [this](const QString &tag) {
            const QRectF box = realBox(tag);
            m_browser->moveMouse(box.x() + 2, box.y() + 2);
            QTRY_COMPARE(m_styles->label(), tag);
        };
        pointAt(u"main"_s);
        QCOMPARE(value(u"width"_s), u"300px"_s);
        QCOMPARE(rowOf(u"margin"_s), -1);
        pointAt(u"div"_s);
        QCOMPARE(value(u"margin"_s), u"20px auto"_s);
        QCOMPARE(value(u"width"_s), u"400px"_s);
        pointAt(u"p"_s);
        QCOMPARE(m_styles->rowCount(), 3);
        pointAt(u"span"_s);
        QCOMPARE(m_styles->rowCount(), 3);
    }

    void startsOnAPageThatIsAlreadyOpen()
    {
        show(Volcano);
        startCode();
        QSignalSpy read(m_inspector.get(), &PageInspector::documentRead);
        QTRY_COMPARE(read.count(), 1);
        m_browser->moveMouse(60, 60);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
    }

    void everyKindOfPageChange()
    {
        startCode();
        QSignalSpy left(m_inspector.get(), &PageInspector::pageLeft);
        QSignalSpy read(m_inspector.get(), &PageInspector::documentRead);
        // Only a page that was there before can be left.
        QTRY_COMPARE(read.count(), 1);
        const auto works = [&](const char *what) {
            QTRY_VERIFY2(left.count() > 0, what);
            const QString url = m_browser->run(u"document.URL"_s).toString();
            QTRY_COMPARE(read.last().first().toJsonObject()["root"_L1]["documentURL"_L1].toString(),
                         url);
            m_browser->moveMouse(300, 500);
            m_browser->moveMouse(60, 60);
            QTRY_COMPARE_WITH_TIMEOUT(m_styles->label(), u"h1"_s, 5000);
            m_styles->setNumber(rowOf(u"font-size"_s), 70);
            QTRY_COMPARE(
                    m_browser->run(u"getComputedStyle(document.querySelector('h1')).fontSize"_s)
                            .toString(),
                    u"70px"_s);
            left.clear();
        };
        const QString first = write(u"1.html"_s, Volcano);
        m_browser->open(first);
        works("first page");
        m_browser->open(write(u"2.html"_s, Volcano));
        works("another file");
        const QString data = u"data:text/html,<h1 style='margin:40px'>Data</h1>"_s;
        m_browser->open(data);
        works("another process");
        m_browser->expectLoad();
        m_browser->call(u"Page.reload"_s);
        m_browser->waitForLoad();
        works("reload");
        m_browser->run(u"history.back()"_s);
        QTRY_COMPARE(m_browser->run(u"document.URL"_s).toString().section(u'/', -1), u"2.html"_s);
        works("back");
        m_browser->run(u"document.open(); document.write('<h1 style=\"margin:40px\">x</h1>');"
                       "document.close()"_s);
        m_browser->moveMouse(300, 500);
        m_browser->moveMouse(60, 60);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        m_browser->open(u"about:blank"_s);
        QTRY_VERIFY(left.count() > 0);
        QTRY_COMPARE(m_styles->label(), QString());
    }

    void outlineFollowsScrolling()
    {
        startCode();
        show(Volcano);
        m_browser->moveMouse(60, 60);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        QTRY_COMPARE(m_inspector->pageSize().height(), 3000);
        QCOMPARE(m_inspector->viewSize(), QSizeF(800, 600));

        m_browser->run(u"scrollTo(0, 15)"_s);
        QTRY_COMPARE(m_inspector->box(), QRectF(40, 25, 600, 120));
        QCOMPARE(m_inspector->scroll(), QPointF(0, 15));
        // The mouse stands still and the paragraph moves under it.
        m_browser->run(u"scrollTo(0, 160)"_s);
        QTRY_COMPARE(m_styles->label(), u"p"_s);
        QCOMPARE(m_inspector->box(), realBox(u"p"_s));
    }

    void outlineFollowsAnimation()
    {
        startCode();
        show(u"<style>body { margin: 0 } div { width: 100px; height: 100px }"
             " .go { animation: go 100s linear } @keyframes go { to { translate: 100000px } }"
             "</style><div>x</div>"_s);
        m_browser->moveMouse(50, 50);
        QTRY_COMPARE(m_styles->label(), u"div"_s);
        // Only now, or it is gone before the mouse is there.
        m_browser->run(u"document.querySelector('div').className = 'go'"_s);
        const double before = m_inspector->box().x();
        QTRY_VERIFY(m_inspector->box().x() > before + 20);
        m_browser->run(u"document.getAnimations()[0].pause(), document.getAnimations()[0].ready"
                       ".then(() => 0)"_s);
        const QRectF end = realBox(u"div"_s);
        QTRY_COMPARE(m_inspector->box(), end);
    }

    void reportsOnlyChanges()
    {
        startCode();
        show(Volcano);
        m_browser->moveMouse(60, 60);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        waitForFrames(3);
        int before = reportCount();
        waitForFrames(30);
        QCOMPARE(reportCount(), before);
        // Many moves inside one element change nothing either.
        for (int x = 60; x < 90; ++x)
            m_browser->moveMouse(x, 70);
        waitForFrames(3);
        QCOMPARE(reportCount(), before);
        // Many changes in one frame are one report.
        before = reportCount();
        m_browser->run(u"new Promise(done => requestAnimationFrame(() => {"
                       " for (let y = 1; y <= 20; ++y) scrollTo(0, y); done(); }))"_s);
        waitForFrames(3);
        QCOMPARE(reportCount(), before + 1);
    }

    void elementStaysWhenTheMouseLeaves()
    {
        startCode();
        show(Volcano);
        m_browser->moveMouse(60, 60);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        m_browser->moveMouse(-10, -10);
        m_browser->run(u"scrollTo(0, 100)"_s);
        QTRY_COMPARE(m_inspector->box(), QRectF(40, -60, 600, 120));
        // Out of the view there is nothing to outline, but it is still the element.
        QVERIFY(m_inspector->isSeen());
        m_browser->run(u"scrollTo(0, 160)"_s);
        QTRY_VERIFY(!m_inspector->isSeen());
        QCOMPARE(m_inspector->box(), QRectF());
        QCOMPARE(m_styles->label(), u"h1"_s);
    }

    void whatCanBeSeen_data()
    {
        QTest::addColumn<QString>("html");
        // Empty when it can't be seen.
        QTest::addColumn<QRectF>("seen");

        const QRectF nothing;
        const QRectF all(20, 20, 200, 100);
        const auto add = [](const char *name, const QString &html, const QRectF &seen) {
            QTest::newRow(name) << html << seen;
        };
        add("plain", u"<em></em>"_s, all);

        add("no box", u"<em style='display: none'></em>"_s, nothing);
        add("invisible", u"<em style='visibility: hidden'></em>"_s, nothing);
        add("in something invisible", u"<div style='visibility: hidden'><em></em></div>"_s,
            nothing);
        add("visible in something invisible",
            u"<div style='visibility: hidden'><em style='visibility: visible'></em></div>"_s, all);
        add("transparent", u"<em style='opacity: 0'></em>"_s, nothing);
        add("in something transparent", u"<div style='opacity: 0'><em></em></div>"_s, nothing);
        add("half transparent", u"<div style='opacity: 0.5'><em></em></div>"_s, all);
        add("skipped", u"<div style='content-visibility: hidden'><em></em></div>"_s, nothing);

        // As the table of contents of a Wikipedia article, while it is closed.
        add("in a closed menu",
            u"<div style='position: absolute; height: 32px; width: 300px; overflow: hidden auto;"
            " visibility: hidden; opacity: 0'><em></em></div>"_s,
            nothing);
        const QString box = u"<div style='position: absolute; left: 0; top: 0; width: 100px;"
                            " height: 80px; overflow: %1'>%2</div>"_s;
        add("partly cut off", box.arg(u"hidden"_s, u"<em></em>"_s), {20, 20, 80, 60});
        add("scrolled out of an inner box", box.arg(u"auto"_s, u"<em style='top: 300px'></em>"_s),
            nothing);
        add("cut off in one direction",
            u"<div style='position: absolute; width: 100px; height: 80px; overflow-x: clip'>"
            "<em></em></div>"_s,
            {20, 20, 80, 100});
        add("not placed in what cuts off",
            u"<div style='width: 100px; height: 40px; overflow: hidden'><em></em></div>"_s, all);
        add("fixed", box.arg(u"hidden"_s, u"<em style='position: fixed'></em>"_s), all);
        add("fixed in something moved",
            u"<div style='width: 100px; height: 80px; overflow: hidden; transform: scale(1)'>"
            "<em style='position: fixed'></em></div>"_s,
            {20, 20, 80, 60});
        add("in something enlarged",
            u"<div style='position: absolute; width: 60px; height: 50px; overflow: hidden;"
            " transform: scale(2); transform-origin: 0 0'><em></em></div>"_s,
            {40, 40, 80, 60});
        add("body that cuts off",
            u"<style>body { overflow: hidden; height: 50px }</style><em></em>"_s, all);
        add("only for screen readers",
            u"<em style='width: 1px; height: 1px; clip: rect(0 0 0 0)'></em>"_s, nothing);
        add("cut out by a shape", u"<em style='clip-path: inset(50%)'></em>"_s, nothing);
        add("round", u"<em style='clip-path: circle(40%)'></em>"_s, all);

        const QString over = u"<em></em><div style='position: absolute; left: 0; top: 0;"
                             " width: %1px; height: 300px; %2'></div>"_s;
        add("covered", over.arg(u"400"_s, u"background: white"_s), nothing);
        add("partly covered", over.arg(u"100"_s, u"background: white"_s), all);
        add("behind something clear", over.arg(u"400"_s, u""_s), all);
        add("behind a shadow", over.arg(u"400"_s, u"background: rgb(0 0 0 / 50%)"_s), all);
        add("behind something transparent", over.arg(u"400"_s, u"background: white; opacity: 0"_s),
            all);
        add("behind a link that is stretched",
            u"<style>a { position: absolute; left: 0; top: 200px; background: white } a::after {"
            " content: ''; position: fixed; inset: 0 }</style><em></em><a href='#x'>x</a>"_s,
            all);
        add("behind the things in it",
            u"<em><i style='display: block; height: 100px; background: white'></i></em>"_s, all);
        add("not for the mouse", u"<em style='pointer-events: none'></em>"_s, all);

        add("outside of the view", u"<em style='top: 2000px'></em>"_s, nothing);
        add("partly outside of the view", u"<em style='left: -50px'></em>"_s, {-50, 20, 200, 100});
        add("in a shadow root",
            u"<x-card></x-card><script>document.querySelector('x-card')"
            ".attachShadow({mode: 'open'}).innerHTML = '<slot></slot>'; document.querySelector("
            "'x-card').innerHTML = '<em></em>'</script>"_s,
            all);
        add("in a shadow root that is covered",
            u"<x-card><em></em></x-card><div style='position: absolute; inset: 0;"
            " background: white'></div><script>document.querySelector('x-card')"
            ".attachShadow({mode: 'open'}).innerHTML = '<slot></slot>'</script>"_s,
            nothing);

        // Then it is where the things in it are.
        const QString inner = u"<i style='position: absolute; left: 30px; top: 40px; width: 50px;"
                              " height: 60px'></i>"_s;
        add("without a box", u"<em style='display: contents'>%1</em>"_s.arg(inner),
            {30, 40, 50, 60});
        add("without a size",
            u"<em style='position: static; display: block; height: 0'>%1</em>"_s.arg(inner),
            {30, 40, 50, 60});
        add("without a size, and invisible",
            u"<em style='position: static; display: block; height: 0; visibility: hidden'>%1</em>"_s
                    .arg(inner),
            nothing);
    }
    void whatCanBeSeen()
    {
        QFETCH(QString, html);
        QFETCH(QRectF, seen);
        startCode();
        const auto find = showAndFind(
                u"<!doctype html><style>body { margin: 0; height: 3000px } em { position:"
                " absolute; left: 20px; top: 20px; width: 200px; height: 100px; background: red }"
                "</style>"_s
                + html);
        QTRY_VERIFY(find(u"EM"_s) != 0);
        m_inspector->pointAt(find(u"EM"_s));
        QTRY_COMPARE(m_inspector->nodeId(), find(u"EM"_s));
        QCOMPARE(m_inspector->box(), seen);
        QCOMPARE(m_inspector->isSeen(), !seen.isEmpty());
    }

    // The menu opens, and closes again.
    void elementAppears()
    {
        startCode();
        const auto find = showAndFind(
                u"<!doctype html><style>em { display: block; height: 50px } div { visibility:"
                " hidden; opacity: 0 } .open { visibility: visible; opacity: 1 }</style>"
                "<div><em>Etymology</em></div>"_s);
        m_inspector->pointAt(find(u"EM"_s));
        QTRY_COMPARE(m_inspector->nodeId(), find(u"EM"_s));
        QVERIFY(!m_inspector->isSeen());
        m_browser->run(u"document.querySelector('div').className = 'open'"_s);
        QTRY_VERIFY(m_inspector->isSeen());
        QCOMPARE(m_inspector->box(), realBox(u"em"_s));
        m_browser->run(u"document.querySelector('div').className = ''"_s);
        QTRY_VERIFY(!m_inspector->isSeen());
        QCOMPARE(m_inspector->box(), QRectF());
    }

    void elementInAScrolledFrame()
    {
        startCode();
        const auto find = showAndFind(
                u"<!doctype html><style>body { margin: 0 } iframe { position: absolute; left:"
                " 30px; top: 40px; width: 300px; height: 200px; border: 5px solid; padding: 2px }"
                "</style><iframe srcdoc=\"<style>body { margin: 0; height: 900px } em { position:"
                " absolute; left: 10px; top: 100px; width: 50px; height: 150px }</style>"
                "<em></em>\"></iframe>"_s);
        m_inspector->setEntered(find(u"IFRAME"_s), true);
        // The page hears a bit later that the frame counts as open.
        int x = 60;
        QTRY_VERIFY((m_browser->moveMouse(x ^= 1, 160), m_styles->label() == "em"));
        // The frame shows only the first 200 pixels.
        QCOMPARE(m_inspector->box(), QRectF(47, 147, 50, 100));
        m_browser->moveMouse(-10, -10);
        m_browser->run(u"document.querySelector('iframe').contentWindow.scrollTo(0, 400)"_s);
        QTRY_VERIFY(!m_inspector->isSeen());
    }

    void transformedFrame_data()
    {
        QTest::addColumn<QString>("transform");
        QTest::addColumn<QRectF>("expected");
        QTest::newRow("scale") << u"transform: scale(2)"_s << QRectF(170, 190, 120, 80);
        QTest::newRow("rotate") << u"transform: rotate(90deg)"_s << QRectF(15, 135, 40, 60);
        QTest::newRow("individual scale") << u"scale: 2"_s << QRectF(170, 190, 120, 80);
    }

    void transformedFrame()
    {
        QFETCH(QString, transform);
        QFETCH(QRectF, expected);
        startCode();
        const auto find = showAndFind(
                u"<!doctype html><style>body {margin: 0} iframe {position: absolute;"
                "left: 100px; top: 100px; width: 200px; height: 150px; border: 10px solid;"
                "padding: 5px; transform-origin: 0 0; %1}</style>"
                "<iframe srcdoc=\"<style>body {margin: 0} em {position: absolute;left: 20px;"
                "top: 30px; width: 60px; height: 40px}</style><em>inside</em>\"></iframe>"_s
                        .arg(transform));
        m_inspector->setEntered(find(u"IFRAME"_s), true);
        int x = qRound(expected.center().x());
        QTRY_VERIFY((m_browser->moveMouse(x ^= 1, expected.center().y()),
                     m_styles->label() == u"em"));
        const QRectF got = m_inspector->box();
        QVERIFY(std::abs(got.x() - expected.x()) < 0.01);
        QVERIFY(std::abs(got.y() - expected.y()) < 0.01);
        QVERIFY(std::abs(got.width() - expected.width()) < 0.01);
        QVERIFY(std::abs(got.height() - expected.height()) < 0.01);
    }

    void sameScreenPointAcrossFrames_data()
    {
        QTest::addColumn<bool>("frameHandoff");
        QTest::newRow("same frame stays still") << false;
        QTest::newRow("child frame takes over") << true;
    }

    void sameScreenPointAcrossFrames()
    {
        QFETCH(bool, frameHandoff);
        showEnteredFrame();
        // Exercise the listener boundary: the parent event and child handoff
        // have the same screen point, but different view-local coordinates.
        inWatcher(u"(() => { const child = document.querySelector('iframe').contentWindow;"
                  "const target = %1;"
                  "wakaba.listener.pointerMoved({screenX: 200, screenY: 200,"
                  "clientX: 200, clientY: 200, timeStamp: performance.now()}, window);"
                  "wakaba.listener.pointerMoved({screenX: 200, screenY: 200,"
                  "clientX: 50, clientY: 50, timeStamp: target.performance.now()}, target);"
                  "})()"_s.arg(frameHandoff ? u"child"_s : u"window"_s));
        QTRY_COMPARE(m_styles->label(), frameHandoff ? u"em"_s : u"iframe"_s);
    }

    void frameClockOrdering_data()
    {
        QTest::addColumn<QString>("scenario");
        QTest::newRow("rounded origins disagree") << u"origins"_s;
        QTest::newRow("sampling brackets the same instant") << u"wide"_s;
        QTest::newRow("an older child event stays old") << u"old"_s;
        QTest::newRow("the same place again after an older event is not the mouse") << u"again"_s;
        QTest::newRow("same physical instant, before and after identical, noise in both directions")
                << u"noise"_s;
    }

    void frameClockOrdering()
    {
        QFETCH(QString, scenario);
        // Both signs and zero-width brackets come from the saved native clock
        // observations. This is representation noise, not a timing allowance.
        const QList<double> noises = scenario == u"noise"
                ? QList<double>{-0.0000000029802322387695312, 0.0000000029802322387695312}
                : QList<double>{0};
        for (const double noise : noises) {
            showEnteredFrame();
            const QString script = uR"(
                (() => {
                    const scenario = '%1';
                    const noise = %2;
                    const child = document.querySelector('iframe').contentWindow;
                    const offset = child.performance.timeOrigin - performance.timeOrigin;
                    const when = Math.ceil(performance.now()) + 10000.1;
                    function event(stamp, other = false) {
                        return {screenX: other ? 400 : 200, screenY: 200,
                            clientX: other ? 150 : 50, clientY: other ? 110 : 50,
                            timeStamp: stamp};
                    }
                    function withClock(before, after, childNow, deliver) {
                        const own = Object.getOwnPropertyDescriptor(performance, 'now');
                        const inner = Object.getOwnPropertyDescriptor(child.performance, 'now');
                        let reads = 0;
                        Object.defineProperty(performance, 'now',
                            {configurable: true, value: () => reads++ ? after : before});
                        Object.defineProperty(child.performance, 'now',
                            {configurable: true, value: () => childNow});
                        try {
                            deliver();
                        } finally {
                            if (own) Object.defineProperty(performance, 'now', own);
                            else delete performance.now;
                            if (inner) Object.defineProperty(child.performance, 'now', inner);
                            else delete child.performance.now;
                        }
                    }
                    function handoff(at, wide = false, other = false) {
                        // The exposed epoch origins need not share the monotonic
                        // rounding used by now()/timeStamp.
                        const stamp = at - offset - 0.2;
                        withClock(at + (wide ? 20 : 4.1), at + (wide ? 80 : 4.1),
                            stamp + (wide ? 50 : 4.1) + noise,
                            () => wakaba.listener.pointerMoved(event(stamp, other), child));
                    }
                    wakaba.listener.pointerMoved({screenX: 200, screenY: 200,
                        clientX: 200, clientY: 200, timeStamp: when}, window);
                    if (scenario === 'old' || scenario === 'again')
                        handoff(when - 10);
                    if (scenario !== 'old')
                        handoff(when, scenario === 'wide');
                    if (scenario === 'wide')
                        globalThis.clockFollowup = () => handoff(when + 1, false, true);
                    return true;
                })()
            )"_s.arg(scenario)
                                           .arg(noise, 0, 'g', 17);
            QVERIFY(inWatcher(script).toBool());
            const bool old = scenario == u"old" || scenario == u"again";
            QTRY_COMPARE(m_styles->label(), old ? u"iframe"_s : u"em"_s);
            QCOMPARE(m_inspector->box(),
                     old ? QRectF(100, 100, 400, 300) : QRectF(140, 160, 120, 80));
            if (scenario == u"wide") {
                QVERIFY(inWatcher(u"clockFollowup(); delete globalThis.clockFollowup; true"_s)
                                .toBool());
                QTRY_COMPARE(m_styles->label(), u"b"_s);
                QCOMPARE(m_inspector->box(), QRectF(340, 280, 120, 80));
            }
        }
    }

    void frameClockResolution_data()
    {
        QTest::addColumn<bool>("topFine");
        QTest::addColumn<bool>("childFine");
        QTest::addColumn<double>("stamp");
        QTest::addColumn<double>("before");
        QTest::addColumn<double>("childNow");
        QTest::addColumn<double>("after");
        QTest::addColumn<double>("fence");
        QTest::addColumn<bool>("accepted");
        QTest::newRow("captured coarse child in fine page, first report")
                << true << false << 114900.0 << 1974000.0 << 123400.0 << 1974045.0 << 1965585.0
                << true;
        QTest::newRow("captured coarse child in fine page, second report")
                << true << false << 114900.0 << 1974110.0 << 123600.0 << 1974110.0 << 1965585.0
                << true;
        for (const bool topFine : {false, true}) {
            for (const bool childFine : {false, true}) {
                const QByteArray pair = QByteArray(topFine ? "fine" : "coarse") + " page, "
                        + (childFine ? "fine" : "coarse") + " child";
                const double error = 2 * (topFine ? 5 : 100) + 2 * (childFine ? 5 : 100);
                QTest::newRow((pair + ", same instant").constData())
                        << topFine << childFine << 114900.0 << 1974100.0 << 123400.0 << 1974100.0
                        << 1965600.0 << true;
                // Use each pair's own bound, not one shared maximum tolerance.
                QTest::newRow((pair + ", exactly at uncertainty boundary").constData())
                        << topFine << childFine << 114900.0 << 1974110.0 << 123600.0 << 1974110.0
                        << 1965410.0 + error << true;
                QTest::newRow((pair + ", just outside uncertainty boundary").constData())
                        << topFine << childFine << 114900.0 << 1974110.0 << 123600.0 << 1974110.0
                        << 1965411.0 + error << false;
                QTest::newRow((pair + ", clearly stale").constData())
                        << topFine << childFine << 104900.0 << 1974110.0 << 123600.0 << 1974110.0
                        << 1965585.0 << false;
            }
        }
    }

    void frameClockResolution()
    {
        QFETCH(bool, topFine);
        QFETCH(bool, childFine);
        QFETCH(double, stamp);
        QFETCH(double, before);
        QFETCH(double, childNow);
        QFETCH(double, after);
        QFETCH(double, fence);
        QFETCH(bool, accepted);
        showEnteredFrame();
        const QString script = uR"(
            (() => {
                const child = document.querySelector('iframe').contentWindow;
                const saved = [];
                function override(object, key, value) {
                    saved.push([object, key, Object.getOwnPropertyDescriptor(object, key)]);
                    Object.defineProperty(object, key, {configurable: true, value});
                }
                let reads = 0;
                override(window, 'crossOriginIsolated', %1);
                override(child, 'crossOriginIsolated', %2);
                override(performance, 'now', () => (reads++ ? %6 : %4) / 1000);
                override(child.performance, 'now', () => %5 / 1000);
                try {
                    wakaba.listener.pointerMoved({screenX: 200, screenY: 200,
                        clientX: 200, clientY: 200, timeStamp: %7 / 1000}, window);
                    wakaba.listener.pointerMoved({screenX: 200, screenY: 200,
                        clientX: 50, clientY: 50, timeStamp: %3 / 1000}, child);
                } finally {
                    for (const [object, key, descriptor] of saved) {
                        if (descriptor) Object.defineProperty(object, key, descriptor);
                        else delete object[key];
                    }
                }
                return true;
            })()
        )"_s.arg(topFine ? u"true"_s : u"false"_s)
                                       .arg(childFine ? u"true"_s : u"false"_s)
                                       .arg(stamp, 0, 'g', 17)
                                       .arg(before, 0, 'g', 17)
                                       .arg(childNow, 0, 'g', 17)
                                       .arg(after, 0, 'g', 17)
                                       .arg(fence, 0, 'g', 17);
        QVERIFY(inWatcher(script).toBool());
        QTRY_COMPARE(m_styles->label(), accepted ? u"em"_s : u"iframe"_s);
        QCOMPARE(m_inspector->box(),
                 accepted ? QRectF(140, 160, 120, 80) : QRectF(100, 100, 400, 300));
    }

    void entersAFrameOnOneMovement()
    {
        showEnteredFrame();
        m_browser->moveMouse(200, 200);
        QTRY_COMPARE(m_styles->label(), u"em"_s);
        QCOMPARE(m_inspector->box(), QRectF(140, 160, 120, 80));
    }

    void aFrameOfAnotherOriginStaysOneElement()
    {
        showEnteredFrame(false);
        QVERIFY(inWatcher(u"document.querySelector('iframe').contentDocument === null"_s).toBool());
        m_browser->moveMouse(200, 200);
        QTRY_COMPARE(m_styles->label(), u"iframe"_s);
        QCOMPARE(m_inspector->box(), QRectF(100, 100, 400, 300));
    }

    // A link that can be clicked all over a card is not what lies there for the eye.
    void whatIsBehindAStretchedLink()
    {
        startCode();
        show(u"<!doctype html><style>body { margin: 0 } section { position: relative; width:"
             " 400px; height: 400px } figure { margin: 0; height: 300px; background: red }"
             " a { display: block; height: 30px } a::after { content: ''; position: absolute;"
             " inset: 0 } s { position: absolute; left: 0; top: 200px; width: 100px; height:"
             " 100px; opacity: 0 }</style>"
             "<section><figure></figure><a href='#x'>Story</a><s></s></section>"_s);
        m_browser->moveMouse(200, 100);
        QTRY_COMPARE(m_styles->label(), u"figure"_s);
        QCOMPARE(m_inspector->box(), QRectF(0, 0, 400, 300));
        m_browser->moveMouse(200, 315);
        QTRY_COMPARE(m_styles->label(), u"a"_s);
        QCOMPARE(m_inspector->box(), QRectF(0, 300, 400, 30));
        // Something transparent in front.
        m_browser->moveMouse(50, 250);
        QTRY_COMPARE(m_styles->label(), u"figure"_s);
    }

    // A site can hide from everybody what is in an element. The mouse is on it all the same,
    // and not on what lies behind it. Where it is can't be known.
    void whatNobodyCanLookInto_data()
    {
        QTest::addColumn<QString>("style");
        QTest::newRow("without a box") << u"display: contents"_s;
        QTest::newRow("with a box somewhere else")
                << u"position: fixed; left: 500px; top: 500px; width: 100px; height: 0"_s;
    }
    void whatNobodyCanLookInto()
    {
        QFETCH(QString, style);
        startCode();
        const auto find = showAndFind(
                u"<!doctype html><style>body { margin: 0 } figure { margin: 0; height: 400px }"
                " em { position: absolute; left: 10px; top: 220px; width: 50px; height: 20px }"
                " x-banner { background: white; %1 }</style><figure></figure><em></em><x-banner>"
                "</x-banner><script>document.querySelector('x-banner').attachShadow({mode:"
                " 'closed'}).innerHTML = '<p style=\"position: fixed; left: 0; top: 200px; margin:"
                " 0; width: 300px; height: 100px; background: white\">Banner</p>'</script>"_s.arg(
                        style));
        m_browser->moveMouse(100, 100);
        QTRY_COMPARE(m_styles->label(), u"figure"_s);
        m_browser->moveMouse(100, 250);
        QTRY_COMPARE(m_styles->label(), u"x-banner"_s);
        QVERIFY(m_inspector->isSeen());
        QCOMPARE(m_inspector->box(), QRectF());
        m_browser->moveMouse(-10, -10);
        waitForFrames(3);
        QVERIFY(m_inspector->isSeen());
        // What it covers can't be seen.
        m_inspector->pointAt(find(u"EM"_s));
        QTRY_COMPARE(m_styles->label(), u"em"_s);
        QVERIFY(!m_inspector->isSeen());
    }

    // On the way over the page, only what the mouse stays on counts.
    void crossingElements()
    {
        startCode();
        show(u"<!doctype html><style>body { margin: 0 } body > * { margin: 0; height: 50px }"
             "</style><h1></h1><h2></h2><h3></h3><h4></h4>"_s);
        QStringList pointed;
        const auto note = [&] {
            if (m_styles->label() != "" && !pointed.endsWith(m_styles->label()))
                pointed << m_styles->label();
        };
        // The first one counts at once.
        m_browser->moveMouse(100, 25);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        connect(m_styles.get(), &StyleModel::labelChanged, this, note);
        // One right after the other, without waiting for answers.
        const auto cross = [&](const QList<QPoint> &places) {
            for (const QPoint &place : places) {
                m_inspector->client()->send(
                        u"Input.dispatchMouseEvent"_s,
                        {{u"type"_s, u"mouseMoved"_s}, {u"x"_s, place.x()}, {u"y"_s, place.y()}});
            }
        };
        cross({{100, 75}, {100, 125}, {100, 175}});
        QTRY_COMPARE(m_styles->label(), u"h4"_s);
        QCOMPARE(pointed, QStringList{u"h4"_s});
        // Nor does it count while the mouse turns out to be only passing by.
        m_browser->moveMouse(100, 125);
        m_inspector->passBy();
        waitForInspector();
        // Also when the page hears of it later.
        m_browser->moveMouse(100, 75, 1s);
        waitToSettle();
        QCOMPARE(m_styles->label(), u"h4"_s);
        // Leaving the page in time chooses nothing.
        cross({{100, 125}, {-10, -10}});
        waitForInspector();
        waitToSettle();
        QCOMPARE(m_styles->label(), u"h4"_s);
    }

    void changedLayoutKeepsTheElement()
    {
        startCode();
        show(u"<style>body { margin: 0 } h1 { font-size: 100px; margin: 0; line-height: 1 }"
             " p { margin: 0; height: 400px }</style><h1>x</h1><p>y</p>"_s);
        m_browser->moveMouse(5, 90);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        m_styles->setNumber(rowOf(u"font-size"_s), 20);
        QTRY_COMPARE(m_inspector->box().height(), 20);
        waitForFrames(3);
        QCOMPARE(m_styles->label(), u"h1"_s);
    }

    void removedElementIsLetGo()
    {
        startCode();
        show(Volcano);
        m_browser->moveMouse(60, 60);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        m_browser->run(u"document.querySelector('h1').remove()"_s);
        QTRY_COMPARE(m_styles->label(), u"body"_s);
        m_browser->moveMouse(-10, -10);
        m_browser->run(u"document.body.remove()"_s);
        QTRY_COMPARE(m_inspector->nodeId(), 0);
        QCOMPARE(m_inspector->box(), QRectF());
        QCOMPARE(m_styles->rowCount(), 0);
    }

    void framesAndShadows()
    {
        startCode();
        show(u"<!doctype html><style>body { margin: 0 } iframe, x-card { position: absolute; "
             u"border: 0;"
             " width: 200px; height: 200px }</style>"
             "<iframe srcdoc='<b>inside</b>'></iframe><x-card style='left: 300px'></x-card>"
             "<script>document.querySelector('x-card').attachShadow({mode: 'open'}).innerHTML ="
             " '<em style=\"display: block; height: 200px\">inside</em>'</script>"_s);
        m_browser->moveMouse(700, 500);
        QTRY_COMPARE(m_styles->label(), u"html"_s);
        m_browser->moveMouse(20, 20);
        QTRY_COMPARE(m_styles->label(), u"iframe"_s);
        QCOMPARE(m_inspector->box(), QRectF(0, 0, 200, 200));
        m_browser->moveMouse(320, 20);
        QTRY_COMPARE(m_styles->label(), u"em"_s);
        m_browser->moveMouse(20, 20);
        QTRY_COMPARE(m_styles->label(), u"iframe"_s);
    }

    // The mouse was here before the choice, but the page hears of it afterwards.
    void lateMouse()
    {
        startCode();
        const auto find = showAndFind(Volcano);
        m_browser->moveMouse(60, 220);
        QTRY_COMPARE(m_styles->label(), u"p"_s);

        QList<int> others;
        const int heading = find(u"H1"_s);
        m_inspector->pointAt(heading);
        QTRY_COMPARE(m_inspector->nodeId(), heading);
        const auto watch = [&] { others.append(m_inspector->nodeId()); };
        connect(m_inspector.get(), &PageInspector::nodeIdChanged, this, watch);
        m_browser->transport.sent.clear();
        m_browser->moveMouse(65, 225, 10s);
        waitForFrames(3);
        // The page itself knows; it wasn't told again.
        QVERIFY(!wasToldToWatch());
        // Nor does the page moving under a mouse that rests count.
        m_browser->run(u"scrollTo(0, 100)"_s);
        QTRY_COMPARE(m_inspector->box(), QRectF(40, -60, 600, 120));
        waitForFrames(3);
        QCOMPARE(others, QList<int>());

        // Where it goes afterwards counts again.
        m_browser->moveMouse(66, 126);
        QTRY_COMPARE(m_styles->label(), u"p"_s);
    }

    // The place of such a mouse is known all the same. When the page puts another element
    // there, that is not the mouse either.
    void pageMovesUnderAMouseHeardLate()
    {
        startCode();
        const auto find = showAndFind(Volcano);
        m_browser->moveMouse(60, 220);
        QTRY_COMPARE(m_styles->label(), u"p"_s);
        const int heading = find(u"H1"_s);
        m_inspector->pointAt(heading);
        QTRY_COMPARE(m_inspector->nodeId(), heading);
        m_browser->moveMouse(65, 225, 10s);
        m_browser->run(u"globalThis.entered = 0;"
                       "document.querySelector('p').addEventListener('pointerout', () => ++entered);"
                       "document.querySelector('p').style.transform = 'translateY(300px)'"_s);
        QTRY_VERIFY(m_browser->run(u"entered"_s).toInt() > 0);
        waitToSettle();
        QCOMPARE(m_inspector->nodeId(), heading);
        QCOMPARE(m_styles->label(), u"h1"_s);

        m_browser->moveMouse(66, 526);
        QTRY_COMPARE(m_styles->label(), u"p"_s);
    }

    void passingByBeforeTheFrameCancelsThePointer()
    {
        startCode();
        show(Volcano);
        m_browser->moveMouse(60, 60);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        const QJsonObject script{
                {u"expression"_s,
                 u"wakaba.listener.pointerMoved({screenX: 900, screenY: 901,"
                 "clientX: 60, clientY: 220, timeStamp: performance.now()}, window);"
                 "wakaba.passBy();"_s},
                {u"contextId"_s, world()}};
        m_inspector->client()->send(u"Runtime.evaluate"_s, script);
        waitForInspector();
        waitToSettle();
        QCOMPARE(m_styles->label(), u"h1"_s);
        m_browser->moveMouse(65, 225);
        QTRY_COMPARE(m_styles->label(), u"p"_s);
    }

    void frontmostFullPageBackground()
    {
        startCode();
        show(u"<!doctype html><style>html, body {margin: 0; height: 100%}"
             "div {position: fixed; inset: 0}</style>"
             "<div style='background: white'></div><div style='background: black'></div>"_s);
        QTRY_COMPARE(m_inspector->background(), u"rgb(0, 0, 0)"_s);
        m_browser->run(u"document.querySelector('div').style.zIndex = '1'"_s);
        QTRY_COMPARE(m_inspector->background(), u"rgb(255, 255, 255)"_s);
    }

    // The same while the page wasn't told about the choice, since it was about the element
    // that is pointed at anyway.
    void lateMouseAfterAFreeChoice()
    {
        startCode();
        const auto find = showAndFind(Volcano);
        m_browser->moveMouse(60, 60);
        QTRY_COMPARE(m_inspector->nodeId(), find(u"H1"_s));
        m_browser->moveMouse(-10, -10);
        m_browser->transport.sent.clear();
        m_inspector->pointAt(find(u"H1"_s));
        QVERIFY(m_browser->transport.sent.isEmpty());

        // Newer than the last movement, and older than the choice.
        const auto time = [this] {
            return m_browser->run(u"performance.timeOrigin + performance.now()"_s).toDouble();
        };
        m_browser->run(u"scrollTo(0, 1)"_s);
        const double before = time();
        QTest::qSleep(3);
        m_inspector->pointAt(find(u"H1"_s));
        QSignalSpy nodes(m_inspector.get(), &PageInspector::nodeIdChanged);
        m_browser->moveMouseAt(60, 220, before / 1000);
        // The page followed the mouse, then it is told.
        QTRY_VERIFY(wasToldToWatch());
        waitForFrames(3);
        QCOMPARE(m_inspector->box(), QRectF(40, 39, 600, 120));
        QCOMPARE(nodes.count(), 0);
        QCOMPARE(m_styles->label(), u"h1"_s);
        // From now on the page knows.
        m_browser->run(u"scrollTo(0, 20)"_s);
        QTRY_COMPARE(m_inspector->box(), QRectF(40, 20, 600, 120));
    }

    // Each frame counts its time from its own beginning.
    void lateMouseInAFrame()
    {
        startCode();
        const auto find = showAndFind(
                u"<!doctype html><style>body { margin: 0 } iframe { position: absolute; border: 0;"
                " left: 0; top: 200px; width: 200px; height: 200px } h1 { margin: 0; height: 100px "
                "}"
                "</style><h1>Outside</h1>"_s);
        // It begins later than the page around it.
        QTest::qSleep(300);
        m_browser->run(u"document.body.append(Object.assign(document.createElement('iframe'),"
                       " {srcdoc: '<b>inside</b>'}))"_s);
        m_browser->moveMouse(20, 220);
        QTRY_COMPARE(m_styles->label(), u"iframe"_s);
        m_inspector->pointAt(find(u"H1"_s));
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        m_browser->moveMouse(25, 225, 10s);
        waitForFrames(3);
        QCOMPARE(m_inspector->box().y(), 0);
        QCOMPARE(m_styles->label(), u"h1"_s);
        // Made after the choice.
        m_browser->moveMouse(30, 230);
        QTRY_COMPARE(m_styles->label(), u"iframe"_s);
    }

    // The choice took so long to get here that the mouse is somewhere else already.
    void lateChoice()
    {
        startCode();
        const auto find = showAndFind(Volcano);
        m_browser->moveMouse(60, 220);
        const int paragraph = find(u"P"_s);
        QTRY_COMPARE(m_inspector->nodeId(), paragraph);
        // Still the same element, so this is not worth a report.
        m_browser->moveMouse(70, 230);
        waitForFrames(3);
        const auto before = reportCount();
        const QJsonObject script{
                {u"expression"_s, u"wakaba.watch(document.querySelector('h1'), 1)"_s},
                {u"contextId"_s, world()}};
        m_inspector->client()->send(u"Runtime.evaluate"_s, script);
        // The page tells that it stays with the mouse.
        QTRY_COMPARE(reportCount(), before + 1);
        waitForFrames(3);
        QCOMPARE(m_inspector->nodeId(), paragraph);
        QCOMPARE(m_inspector->box(), realBox(u"p"_s));
    }

    // What was there when the menu was asked for, not what is there when it is chosen.
    void elementOfAMenu()
    {
        startCode();
        const auto find = showAndFind(Volcano);
        QTRY_VERIFY(world() != 0);
        const auto elementAt = [&](double x, double y) {
            int found = -1;
            m_inspector->elementAt({x, y}, this, [&](int nodeId) { found = nodeId; });
            [&] { QTRY_VERIFY(found >= 0); }();
            return found;
        };
        m_browser->askForMenu(60, 60);
        m_browser->run(u"document.querySelector('h1').style.top = '500px'"_s);
        QCOMPARE(elementAt(60, 60), find(u"H1"_s));
        // Another place, or an element that is gone: what is there now.
        QCOMPARE(elementAt(60, 220), find(u"P"_s));
        m_browser->run(u"document.querySelector('h1').remove()"_s);
        QCOMPARE(elementAt(60, 60), find(u"BODY"_s));
    }

    void pointingFromTheOtherSide()
    {
        startCode();
        const auto find = showAndFind(Volcano);
        m_browser->moveMouse(60, 220);
        QTRY_COMPARE(m_styles->label(), u"p"_s);
        m_browser->moveMouse(-10, -10);
        m_inspector->pointAt(find(u"H1"_s));
        QTRY_COMPARE(m_inspector->nodeId(), find(u"H1"_s));
        QTRY_COMPARE(m_inspector->box(), QRectF(40, 40, 600, 120));
        // The outline stays on it while the page moves.
        m_browser->run(u"scrollTo(0, 100)"_s);
        QTRY_COMPARE(m_inspector->box().y(), -60);
        m_browser->moveMouse(60, 120);
        QTRY_COMPARE(m_styles->label(), u"p"_s);
        // Text stands for the element around it. The first text is the page's title.
        m_inspector->pointAt(find(u"#text"_s));
        QTRY_COMPARE(m_styles->label(), u"title"_s);
    }

    void asking()
    {
        startCode();
        show(Volcano);
        m_browser->run(u"scrollTo(0, 30)"_s);
        QTRY_COMPARE(m_inspector->scroll(), QPointF(0, 30));
        int found = -1;
        m_inspector->nodeAt({60, 40}, this, [&](int nodeId) { found = nodeId; });
        QTRY_VERIFY(found > 0);
        QRectF box;
        m_inspector->boxOf(found, this, [&](QRectF b) { box = b; });
        QTRY_COMPARE(box, QRectF(40, 10, 600, 120));
        std::optional<PageInspector::Styles> styles;
        m_inspector->computedStyles(found, this, [&](const auto &s) { styles = s; });
        QTRY_VERIFY(styles);
        QCOMPARE(styles->value(u"font-size"_s), u"48px"_s);
        // Outside of the page there is nothing.
        m_inspector->nodeAt({60, 5000}, this, [&](int nodeId) { found = nodeId; });
        QTRY_COMPARE(found, 0);
    }

    void screenScaleIsNotZoom()
    {
        startCode();
        show(Volcano);
        m_browser->call(u"Emulation.setDeviceMetricsOverride"_s,
                        {{u"width"_s, 800},
                         {u"height"_s, 600},
                         {u"deviceScaleFactor"_s, 2},
                         {u"mobile"_s, false}});
        QTRY_COMPARE(m_browser->run(u"devicePixelRatio"_s).toInt(), 2);
        m_browser->moveMouse(60, 60);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        waitForFrames(3);
        QCOMPARE(m_inspector->zoom(), 1);
        QCOMPARE(m_inspector->box(), QRectF(40, 40, 600, 120));
    }

    void pageCannotSeeOrFoolIt()
    {
        const QString page = QLatin1StringView(Volcano)
                + u"<script>document.elementFromPoint = () => document.body;"
                  "Element.prototype.getBoundingClientRect = () => new DOMRect(1, 2, 3, 4);"
                  "Element.prototype.computedStyleMap = () => new Map([['width', 'auto']]);"
                  "JSON.stringify = () => 'fooled';</script>"_s;
        const QString names = u"[...Object.getOwnPropertyNames(window),"
                              "...Object.getOwnPropertyNames(document)].sort().join()"_s;
        show(page);
        const QString before = m_browser->run(names).toString();
        startCode();
        QSignalSpy read(m_inspector.get(), &PageInspector::documentRead);
        QTRY_COMPARE(read.count(), 1);
        m_browser->moveMouse(60, 60);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        QCOMPARE(m_inspector->box(), QRectF(40, 40, 600, 120));
        QCOMPARE(value(u"width"_s), u"600px"_s);
        QCOMPARE(m_browser->run(names).toString(), before);
        show(page);
        QCOMPARE(m_browser->run(names).toString(), before);

        // The page can't move the mouse.
        m_browser->moveMouse(60, 61);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        m_browser->run(u"document.querySelector('p').dispatchEvent(new PointerEvent('pointermove',"
                       " {clientX: 60, clientY: 220, bubbles: true}))"_s);
        waitForFrames(3);
        QCOMPARE(m_styles->label(), u"h1"_s);
    }

    // Names in the page's HTML hide built-in ones, in every world.
    void namesInThePageDontMatter()
    {
        show(u"<!doctype html><style>body { margin: 0 } form { width: 300px; height: 200px }"
             " input { display: none }</style><p id='wakaba' hidden></p>"
             "<img name='elementFromPoint' hidden><img name='documentElement' hidden>"
             "<img name='scrollingElement' hidden><form><input name='getBoundingClientRect'>"
             "<input name='isConnected'><input name='shadowRoot'><input name='nodeType'>"
             "<input name='parentElement'><input name='computedStyleMap'></form>"_s);
        startCode();
        QSignalSpy read(m_inspector.get(), &PageInspector::documentRead);
        QTRY_COMPARE(read.count(), 1);
        m_browser->moveMouse(60, 60);
        QTRY_COMPARE(m_styles->label(), u"form"_s);
        QCOMPARE(m_inspector->box(), QRectF(0, 0, 300, 200));
        QCOMPARE(value(u"width"_s), u"300px"_s);
        const int form = m_inspector->nodeId();
        m_browser->moveMouse(700, 500);
        QTRY_COMPARE(m_styles->label(), u"html"_s);
        m_inspector->pointAt(form);
        QTRY_COMPARE(m_styles->label(), u"form"_s);
    }

    void crashedPage()
    {
        startCode();
        show(Volcano);
        m_browser->moveMouse(60, 60);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        QTRY_VERIFY(m_styles->rowCount() > 0);
        QVERIFY(!m_inspector->box().isEmpty());
        m_browser->crash();
        QTRY_COMPARE(m_styles->label(), QString());
        QCOMPARE(m_styles->rowCount(), 0);
        QCOMPARE(m_inspector->nodeId(), 0);
        QCOMPARE(m_inspector->box(), QRectF());
        show(Volcano);
        m_browser->moveMouse(300, 500);
        m_browser->moveMouse(60, 60);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        QTRY_VERIFY(m_styles->rowCount() > 0);
        QVERIFY(m_inspector->nodeId() != 0);
        QVERIFY(!m_inspector->box().isEmpty());
    }

    void dragAndUndo_data()
    {
        QTest::addColumn<QString>("attribute");
        QTest::addColumn<QString>("dragged");

        QTest::newRow("no attribute") << u""_s << u" style=\"font-size: 78px;\""_s;
        QTest::newRow("empty attribute") << u" style=\"\""_s << u" style=\"font-size: 78px;\""_s;
        QTest::newRow("untidy") << u" style=\"COLOR:red;;font-size:  1em ;/*;*/ x\""_s
                                << u" style=\"COLOR:red;;font-size:  78px ;/*;*/ x\""_s;
        QTest::newRow("several lines")
                << u" style=\"color: red;\n  background: url('a;b')\n\""_s
                << u" style=\"color: red;\n  background: url('a;b'); font-size: 78px;\""_s;
    }

    void dragAndUndo()
    {
        QFETCH(QString, attribute);
        QFETCH(QString, dragged);
        startCode();
        // A strict page blocks styles in attributes: those of its scripts, and its own too.
        const QString strict = u"<meta http-equiv='Content-Security-Policy'"
                               " content=\"default-src 'self'; style-src 'self'\">"_s;
        show((attribute.contains(u':') ? QString() : strict)
             + u"<h1%1>Hello</h1>"_s.arg(attribute));
        const QString original = outerHtml(u"h1"_s);
        const QString before = m_browser
                                       ->run(u"getComputedStyle(document.querySelector('h1'))"
                                             ".fontSize"_s)
                                       .toString();
        const QRectF box = realBox(u"h1"_s);
        m_browser->moveMouse(box.x() + 5, box.y() + 5);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        const int row = rowOf(u"font-size"_s);
        QCOMPARE(value(row), before);

        m_browser->transport.sent.clear();
        for (int px = 49; px <= 78; ++px)
            m_styles->setNumber(row, px);
        QCOMPARE(value(row), u"78px"_s);
        QTRY_COMPARE(outerHtml(u"h1"_s), u"<h1%1>Hello</h1>"_s.arg(dragged));
        QCOMPARE(m_browser->run(u"getComputedStyle(document.querySelector('h1')).fontSize"_s)
                         .toString(),
                 u"78px"_s);
        QCOMPARE(value(row, StyleModel::PreviousRole), before);
        QStringList wire;
        for (const QJsonObject &message : std::as_const(m_browser->transport.sent))
            wire.append(message.value("method"_L1).toString());
        qInfo() << "30 changes at once:" << wire;
        // The first one waits for the present text, and by then only the last value is left.
        QCOMPARE(wire.count(u"CSS.setStyleTexts"_s), 1);

        m_styles->undo(row);
        QTRY_COMPARE(outerHtml(u"h1"_s), original);
        QTRY_COMPARE(value(row), before);
        QCOMPARE(value(row, StyleModel::PreviousRole), QString());
        QCOMPARE(m_browser->run(u"getComputedStyle(document.querySelector('h1')).fontSize"_s)
                         .toString(),
                 before);
    }

    void dragAtMouseSpeed()
    {
        startCode();
        show(Volcano);
        m_browser->moveMouse(60, 60);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        m_browser->transport.sent.clear();
        for (int px = 49; px <= 78; ++px) {
            m_styles->setNumber(0, px);
            QTest::qWait(8);
        }
        QTRY_COMPARE(outerHtml(u"h1"_s),
                     u"<h1 style=\"font-size: 78px;\">How volcanoes form</h1>"_s);
        QHash<QString, int> wire;
        for (const QJsonObject &message : std::as_const(m_browser->transport.sent))
            ++wire[message.value("method"_L1).toString()];
        qInfo() << "30 changes, 8 ms apart:" << wire;
    }

    void changesSurviveLookingElsewhere()
    {
        startCode();
        show(Volcano);
        m_browser->moveMouse(60, 60);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        m_styles->setNumber(0, 60);
        m_styles->setColor(1, u"#ff0000"_s);
        m_browser->moveMouse(60, 220);
        QTRY_COMPARE(m_styles->label(), u"p"_s);
        QCOMPARE(value(u"font-size"_s, StyleModel::PreviousRole), QString());
        m_browser->moveMouse(60, 60);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        QCOMPARE(value(u"font-size"_s), u"60px"_s);
        QCOMPARE(value(u"font-size"_s, StyleModel::PreviousRole), u"48px"_s);
        QCOMPARE(value(u"color"_s, StyleModel::PreviousRole), u"#263653"_s);
        m_styles->undo(rowOf(u"font-size"_s));
        QTRY_COMPARE(outerHtml(u"h1"_s),
                     u"<h1 style=\"color: #FF0000;\">How volcanoes form</h1>"_s);
    }

    void refusedByThePage()
    {
        startCode();
        show(QLatin1StringView(Volcano) + u"<style>h1 { font-size: 48px !important }</style>"_s);
        m_browser->moveMouse(60, 60);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        m_styles->setNumber(0, 90);
        QCOMPARE(value(0), u"90px"_s);
        QTRY_COMPARE(value(0), u"48px"_s);
    }

    void pageChangesItsOwnStyleToo()
    {
        startCode();
        show(Volcano);
        m_browser->moveMouse(60, 60);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        m_styles->setNumber(0, 60);
        QTRY_COMPARE(outerHtml(u"h1"_s),
                     u"<h1 style=\"font-size: 60px;\">How volcanoes form</h1>"_s);
        m_browser->run(u"document.querySelector('h1').style.color = 'blue'"_s);
        QTRY_COMPARE(value(u"color"_s), u"#0000FF"_s);
        m_styles->setNumber(0, 70);
        QTRY_COMPARE(outerHtml(u"h1"_s),
                     u"<h1 style=\"color: blue; font-size: 70px;\">"
                     "How volcanoes form</h1>"_s);
        m_styles->undo(0);
        QTRY_COMPARE(outerHtml(u"h1"_s), u"<h1 style=\"color: blue;\">How volcanoes form</h1>"_s);
        QTRY_COMPARE(value(0), u"48px"_s);
    }

    void everyNodeArrives()
    {
        startCode();
        QHash<int, QString> nodes;
        std::function<void(const QJsonObject &)> add = [&](const QJsonObject &node) {
            nodes.insert(node.value("nodeId"_L1).toInt(), node.value("nodeName"_L1).toString());
            for (const auto &key : {"children"_L1, "shadowRoots"_L1}) {
                for (const auto &child : node.value(key).toArray())
                    add(child.toObject());
            }
            if (node.contains("contentDocument"_L1))
                add(node.value("contentDocument"_L1).toObject());
        };
        connect(m_inspector.get(), &PageInspector::documentRead, this,
                [&](const QJsonObject &document) {
                    nodes.clear();
                    add(document.value("root"_L1).toObject());
                });
        connect(m_inspector.get(), &PageInspector::domEvent, this,
                [&](const QString &method, const QJsonObject &params) {
                    if (method == "DOM.childNodeInserted"_L1)
                        add(params.value("node"_L1).toObject());
                    for (const auto &node : params.value("nodes"_L1).toArray())
                        add(node.toObject());
                });
        const auto count = [&](const QString &name) { return nodes.values().count(name); };

        show(Volcano);
        QTRY_COMPARE(count(u"H1"_s), 1);
        m_browser->run(u"document.body.insertAdjacentHTML('beforeend',"
                       "'<ul><li><b>one</b></li><li><b>two</b><i>three</i></li></ul>')"_s);
        QTRY_COMPARE(count(u"B"_s), 2);
        QTRY_COMPARE(count(u"I"_s), 1);
        m_browser->run(u"document.body.append(Object.assign(document.createElement('iframe'),"
                       "{srcdoc: '<nav><s>x</s></nav>'}))"_s);
        QTRY_COMPARE(count(u"S"_s), 1);

        // Deeper than one message can carry.
        const int depth = 450;
        show(u"<div>"_s.repeated(depth) + u"<em>bottom</em>"_s);
        QTRY_COMPARE(count(u"DIV"_s), depth);
        QCOMPARE(count(u"EM"_s), 1);
        const QRectF box = realBox(u"em"_s);
        m_browser->moveMouse(box.x() + 2, box.y() + 2);
        QTRY_COMPARE(m_styles->label(), u"em"_s);

        // Scripts can build deeper pages than HTML can: this one before the first reading,
        // and once more in the open page.
        const QString build = u"(name => { let inner = document.body; for (let i = 0; i < 900; ++i)"
                              " inner = inner.appendChild(document.createElement(name)); })"_s;
        show(u"<body><script>%1('section')</script>"_s.arg(build));
        QTRY_COMPARE(count(u"SECTION"_s), 900);
        m_browser->run(build + u"('article')"_s);
        QTRY_COMPARE(count(u"ARTICLE"_s), 900);
    }

    void lineBreaksArrive()
    {
        startCode();
        QSignalSpy read(m_inspector.get(), &PageInspector::documentRead);
        show(u"<body><pre><b>one</b>\n<b>two</b></pre>\n<p>x</p></body>"_s);
        QTRY_VERIFY(!read.isEmpty()
                    && read.last()
                               .first()
                               .toJsonObject()["root"_L1]["documentURL"_L1]
                               .toString()
                               .endsWith("page.html"_L1));
        const QJsonValue body = read.last().first().toJsonObject()["root"_L1]["children"_L1][0]
                                                                  ["children"_L1][1]["children"_L1];
        QCOMPARE(body[0]["children"_L1][1]["nodeValue"_L1], u"\n"_s);
        QCOMPARE(body[1]["nodeValue"_L1], u"\n"_s);
    }

    void attributesOnRequest()
    {
        startCode();
        show(Volcano);
        m_browser->moveMouse(60, 60);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        QSignalSpy attributes(m_inspector.get(), &PageInspector::attributesRead);
        connect(m_inspector.get(), &PageInspector::domEvent, this,
                [this](const QString &method, const QJsonObject &params) {
                    if (method == "DOM.inlineStyleInvalidated"_L1)
                        m_inspector->requestAttributes({params["nodeIds"_L1][0].toInt()});
                });
        m_browser->run(u"document.querySelector('h1').style.color = 'blue'"_s);
        QTRY_COMPARE(attributes.count(), 1);
        QCOMPARE(attributes[0][0].toInt(), m_inspector->nodeId());
        QCOMPARE(attributes[0][1].toJsonObject(),
                 QJsonObject({{u"attributes"_s, QJsonArray{u"style"_s, u"color: blue;"_s}}}));
    }

    // A change made while the page is still loading; the ids are new when it has loaded.
    void changeSurvivesNewIds()
    {
        startCode();
        show(Volcano);
        m_browser->moveMouse(60, 60);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        QSignalSpy changed(m_styles.get(), &StyleModel::elementChanged);
        m_styles->setNumber(0, 60);
        QTRY_COMPARE(changed.count(), 1);
        const int before = m_inspector->nodeId();
        QCOMPARE(changed[0], QVariantList({before, true}));
        m_browser->moveMouse(60, 220);
        QTRY_COMPARE(m_styles->label(), u"p"_s);
        m_inspector->requestDocument();
        QTRY_COMPARE(changed.count(), 2);
        QVERIFY(changed[1][0].toInt() != before);
        m_browser->moveMouse(60, 60);
        QTRY_COMPARE(m_styles->label(), u"h1"_s);
        QCOMPARE(changed[1], QVariantList({m_inspector->nodeId(), true}));
        m_styles->undo(0);
        QTRY_COMPARE(changed.count(), 3);
        QCOMPARE(changed[2], QVariantList({m_inspector->nodeId(), false}));
    }

    void colorsLikeTheBrowser_data()
    {
        QTest::addColumn<QString>("color");
        for (const char *color :
             {"red", "#12345678", "hsl(200 50% 40%)", "oklch(0.7 0.15 200)", "oklch(0.5 0.2 none)",
              "oklab(0.6 0.1 -0.1 / 0.5)", "color(srgb 0.2 0.4 0.6)", "hwb(90 10% 20%)",
              "color-mix(in srgb, red, blue)", "color-mix(in oklab, red 20%, white)"}) {
            QTest::newRow(color) << QString::fromLatin1(color);
        }
    }

    void colorsLikeTheBrowser()
    {
        QFETCH(QString, color);
        startCode();
        show(u"<body style='height: 500px; background: %1'>"_s.arg(color));
        m_browser->moveMouse(60, 60);
        QTRY_COMPARE(m_styles->label(), u"body"_s);
        const QJsonArray pixel =
                m_browser
                        ->run(u"(() => { const c = new OffscreenCanvas(1, 1).getContext('2d',"
                              " {colorSpace: 'srgb'}); c.fillStyle = getComputedStyle("
                              "document.body).backgroundColor; c.fillRect(0, 0, 1, 1);"
                              " return [...c.getImageData(0, 0, 1, 1).data]; })()"_s)
                        .toArray();
        const auto ours = parseQtHex(value(u"background-color"_s, StyleModel::ColorRole));
        QVERIFY2(ours, qPrintable(value(u"background-color"_s)));
        const int channels[]{ours->red, ours->green, ours->blue, ours->alpha};
        for (int i = 0; i < 4; ++i)
            QVERIFY2(std::abs(channels[i] - pixel[i].toInt()) <= 1,
                     qPrintable(value(u"background-color"_s)));
    }
};

QTEST_GUILESS_MAIN(TestRealPage)
#include "tst_realpage.moc"
