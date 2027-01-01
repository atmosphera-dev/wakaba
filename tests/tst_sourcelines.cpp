// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sourcelines.h"

#include "fakepage.h"
#include "sourcetext.h"

#include <QTest>

#include <algorithm>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestSourceLines : public QObject
{
    Q_OBJECT

private:
    // A page with this in its body, and the source for it.
    struct Written
    {
        explicit Written(const QString &body)
            : page(u"<!DOCTYPE html><html><body>"_s + body + u"</body></html>"_s)
        {
            tree.setDocument(page.document());
        }

        void open(int nodeId, FoldKind kind) { state.open.insert(foldIdOf(nodeId, kind)); }
        // Everything between <body> and </body>, without its indent.
        QString text() const
        {
            QList<SourceRow> rows = writer.all();
            rows.removeFirst();
            rows.removeLast();
            for (SourceRow &row : rows)
                --row.indent;
            return sourceText(rows);
        }

        // What can be edited, line by line: what is shown, and the real value it stands for.
        QStringList pieces() const
        {
            QStringList found;
            for (const SourceRow &row : writer.all()) {
                for (const SourceSpan &span : row.spans) {
                    const DomNode *node = tree.node(span.place.node);
                    if (!node)
                        continue;
                    const auto attribute = std::ranges::find(node->attributes, span.place.attribute,
                                                             &DomAttribute::name);
                    const QString value =
                            span.place.attribute.isEmpty() ? node->value : attribute->value;
                    found << span.place.attribute + u'[' + span.text + u"] "_s
                                    + value.sliced(span.start, span.length);
                }
            }
            return found;
        }

        FakePage page;
        DomTree tree;
        SourceState state;
        SourceWriter writer{tree, state};
    };

private slots:
    void lines_data()
    {
        QTest::addColumn<QString>("html");
        QTest::addColumn<QString>("text");

        QTest::newRow("short element")
                << u"<h1>How volcanoes form</h1>"_s << u"<h1>How volcanoes form</h1>\n"_s;
        QTest::newRow("empty element") << u"<p></p>"_s << u"<p></p>\n"_s;
        QTest::newRow("void element")
                << u"<hr/><img src='a.png' alt=''/>"_s << u"<hr>\n<img src=\"a.png\" alt=\"\">\n"_s;
        QTest::newRow("nested") << u"<ul><li>a</li><li>b</li></ul>"_s
                                << u"<ul>\n  <li>a</li>\n  <li>b</li>\n</ul>\n"_s;
        QTest::newRow("text between elements")
                << u"<p>See <a href='/x'>this</a>, or not</p>"_s
                << u"<p>\n  See \n  <a href=\"/x\">this</a>\n  , or not\n</p>\n"_s;
        QTest::newRow("spaces between elements")
                << u"<p>a</p>\n   <p>b</p>"_s << u"<p>a</p>\n<p>b</p>\n"_s;
        QTest::newRow("line breaks in text")
                << u"<p>\n  one\n  two</p>"_s << u"<p> one two</p>\n"_s;
        QTest::newRow("escaped") << u"<p title='x'>1 &lt; 2 &amp; 3</p>"_s
                                 << u"<p [+1]>1 &lt; 2 &amp; 3</p>\n"_s;
        QTest::newRow("attributes")
                << u"<a class='b' href='?a=1&amp;b=2' id='c' style='color: red'>x</a>"_s
                << u"<a href=\"?a=1&amp;b=2\" style=\"color: red\" [+2]>x</a>\n"_s;
        QTest::newRow("folds")
                << u"<script>a</script><style>b</style><svg><path/></svg><noscript>c</noscript>"
                   "<template><p/></template><!-- d -->"_s
                << u"[+ Show <script> program code]\n[+ Show <style> style rules]\n"
                   "[+ Show <svg> picture code]\n[+ Show <noscript> spare content]\n"
                   "[+ Show <template> hidden pattern]\n[+ Show comment]\n"_s;
        QTest::newRow("iframe") << u"<iframe src='/in'><html><body>in</body></html></iframe>"_s
                                << u"<iframe src=\"/in\">\n  [+ Show page inside <iframe>]\n"
                                   "</iframe>\n"_s;
        QTest::newRow("iframe of another site")
                << u"<iframe src='/in' sandbox=''/>"_s << u"<iframe src=\"/in\" [+1]></iframe>\n"_s;
        QTest::newRow("one wrapper")
                << u"<div><p>a</p></div>"_s << u"[+ Show <div> around this]\n<p>a</p>\n"_s;
        QTest::newRow("wrappers around text")
                << u"<div><div><span><div>a</div></span></div></div>"_s
                << u"[+ Show 3 <div> and <span> around this]\n<div>a</div>\n"_s;
        QTest::newRow("wrappers apart")
                << u"<div><section><div><p>a</p></div></section></div>"_s
                << u"[+ Show <div> around this]\n<section>\n  [+ Show <div> around this]\n"
                   "  <p>a</p>\n</section>\n"_s;
        QTest::newRow("wrapped picture")
                << u"<div><svg/></div>"_s
                << u"[+ Show <div> around this]\n[+ Show <svg> picture code]\n"_s;
        QTest::newRow("pre") << u"<pre>a\n   b &lt; c\n\n</pre>"_s
                             << u"<pre>a\n   b &lt; c\n\n</pre>\n"_s;
        QTest::newRow("pre with elements")
                << u"<pre><code class='x'><b>if</b> a\n  <i id='y'>b</i></code></pre>"_s
                << u"<pre><code [+1]><b>if</b> a\n  <i [+1]>b</i></code></pre>\n"_s;
        QTest::newRow("pre with a fold")
                << u"<pre>a\n b<script>c</script><b>d\n e</b></pre>"_s
                << u"<pre>\n  a\n   b\n  [+ Show <script> program code]\n  <b>d\n   e</b>\n"
                   "</pre>\n"_s;
        QTest::newRow("textarea") << u"<textarea>a\n b</textarea>"_s
                                  << u"<textarea>a\n b</textarea>\n"_s;
        QTest::newRow("shadow root")
                << u"<x-card><shadow-root mode='open'><b>s</b></shadow-root>light</x-card>"_s
                << u"<x-card>\n  <template shadowrootmode=\"open\">\n    <b>s</b>\n"
                   "  </template>\n  light\n</x-card>\n"_s;
        QTest::newRow("browser's shadow root")
                << u"<input type='range'><shadow-root mode='user-agent'><b/></shadow-root></input>"_s
                << u"<input type=\"range\">\n"_s;
    }

    void lines()
    {
        QFETCH(QString, html);
        QFETCH(QString, text);
        QCOMPARE(Written(html).text(), text);
    }

    void volcanoPage()
    {
        const FakePage page(FakePage::read(QFINDTESTDATA("pages/volcano.html")));
        DomTree tree;
        tree.setDocument(page.document());
        const SourceState state;
        const QString text = sourceText(SourceWriter(tree, state).all());
        qInfo().noquote() << "\n" + text;
        QCOMPARE(text,
                 u"[+ Show <head> page information]\n"
                 "<body>\n"
                 "  <article>\n"
                 "    <header>Fieldbook</header>\n"
                 "    <h1>How volcanoes form</h1>\n"
                 "    <p>Deep below our feet, rock can get hot enough to melt. What happens when "
                 "that melted rock finds a way to the surface?</p>\n"
                 "    [+ Show <svg> picture code]\n"
                 "    <h2>From magma to lava</h2>\n"
                 "    <p>Below ground, melted rock is called magma. When it flows out of a "
                 "volcano, we call it lava.</p>\n"
                 "  </article>\n"
                 "</body>\n"_s);
    }

    void nightSkyPage()
    {
        const FakePage page(FakePage::read(QFINDTESTDATA("pages/night-sky.html")));
        DomTree tree;
        tree.setDocument(page.document());
        const SourceState state;
        QCOMPARE(sourceText(SourceWriter(tree, state).all()),
                 u"[+ Show <head> page information]\n"
                 "<body>\n"
                 "  <article>\n"
                 "    <header>Sky Club</header>\n"
                 "    <h1>Find the Big Dipper</h1>\n"
                 "    <p>Look north for seven bright stars. Four make a bowl and three make a "
                 "handle.</p>\n"
                 "    [+ Show <svg> picture code]\n"
                 "    <h2>Follow the pointers</h2>\n"
                 "    <p>The two stars at the far end of the bowl point toward the North "
                 "Star.</p>\n"
                 "  </article>\n"
                 "</body>\n"_s);
    }

    void deepDivPage()
    {
        const int depth = 400;
        Written written(u"<div class='app'>"_s.repeated(depth) + u"<h1>Hi</h1><p>Text</p>"_s
                        + u"</div>"_s.repeated(depth));
        qInfo().noquote() << "\n" + sourceText(written.writer.all());
        QCOMPARE(written.text(),
                 u"[+ Show 399 <div> around this]\n<div [+1]>\n  <h1>Hi</h1>\n  <p>Text</p>\n"
                 "</div>\n"_s);

        for (const int id : written.page.ids())
            written.open(id, FoldKind::Wrapper);
        const QList<SourceRow> rows = written.writer.all();
        // Two for <body>, one for the fold, and two for every <div>.
        QCOMPARE(rows.size(), 2 + 1 + depth * 2 + 2);
        QCOMPARE(rows.at(1).spans.first().text, u"- Hide 399 <div> around this"_s);
        QCOMPARE(rows.at(1 + depth).indent, depth);
    }

    void openFolds()
    {
        Written written(u"<script src='a.js' async=''>if (a &lt; b)\n  c()</script>"
                        "<!-- one\n two --><svg id='s'><circle r='5'/></svg>"
                        "<template><p>t</p></template>"_s);
        written.open(written.page.find(u"script"_s), FoldKind::Contents);
        written.open(written.page.find(u"svg"_s), FoldKind::Contents);
        written.open(written.page.find(u"template"_s), FoldKind::Contents);
        written.open(written.page.findText(u"one"_s), FoldKind::Contents);
        QCOMPARE(
                written.text(),
                u"[- Hide <script> program code]\n<script src=\"a.js\" [+1]>if (a < b)\n"
                "  c()</script>\n[- Hide comment]\n<!-- one\n two -->\n"
                "[- Hide <svg> picture code]\n<svg id=\"s\">\n  <circle r=\"5\"></circle>\n</svg>\n"
                "[- Hide <template> hidden pattern]\n<template>\n  <p>t</p>\n</template>\n"_s);
    }

    void openFrame()
    {
        Written written(u"<iframe><html><head/><body><p>in</p></body></html></iframe>"_s);
        const int frame = written.page.find(u"iframe"_s);
        written.open(written.tree.node(frame)->attached.first(), FoldKind::Contents);
        QCOMPARE(written.text(),
                 u"<iframe>\n  [- Hide page inside <iframe>]\n"
                 "  [+ Show <head> page information]\n  <body>\n    <p>in</p>\n  </body>\n"
                 "</iframe>\n"_s);
    }

    void longValues()
    {
        const QString file = "data:,"_L1 + QString(200, u'x');
        Written written(u"<img alt='a' src='%1'/>"_s.arg(file));
        const int image = written.page.find(u"img"_s);
        QCOMPARE(written.text(),
                 u"<img alt=\"a\" src=\"%1[+146 letters]\">\n"_s.arg(file.first(60)));
        QCOMPARE(written.writer.openingRow(image, 0).foldId, foldIdOf(image, FoldKind::Attributes));
        written.open(image, FoldKind::Attributes);
        QCOMPARE(written.text(), u"<img alt=\"a\" src=\"%1[-146 letters]\">\n"_s.arg(file));
    }

    void openAttributesKeepTheirOrder()
    {
        Written written(u"<a class='b' href='/' id='c'>x</a>"_s);
        const int link = written.page.find(u"a"_s);
        written.open(link, FoldKind::Attributes);
        QCOMPARE(written.text(), u"<a class=\"b\" href=\"/\" id=\"c\" [-2]>x</a>\n"_s);
        const SourceRow row = written.writer.all().at(1);
        QCOMPARE(row.foldId, foldIdOf(link, FoldKind::Attributes));
        QCOMPARE(row.folded, false);
        QCOMPARE(row.element, link);
    }

    void editablePieces_data()
    {
        QTest::addColumn<QString>("html");
        QTest::addColumn<QStringList>("pieces");

        QTest::newRow("text") << u"<h1>Lava</h1>"_s << QStringList{u"[Lava] Lava"_s};
        QTest::newRow("escaped") << u"<p>1 &lt; 2</p>"_s << QStringList{u"[1 &lt; 2] 1 < 2"_s};
        QTest::newRow("spaces around and inside")
                << u"<p>\n  one\n  two\n</p>"_s << QStringList{u"[one two] one\n  two"_s};
        QTest::newRow("only spaces") << u"<p> \n </p>"_s << QStringList();
        QTest::newRow("several texts")
                << u"<p>See <b>this</b>, or not</p>"_s
                << QStringList{u"[See] See"_s, u"[this] this"_s, u"[, or not] , or not"_s};
        QTest::newRow("texts beside each other")
                << u"<p>one<!-- c -->two</p>"_s << QStringList{u"[one] one"_s, u"[two] two"_s};
        QTest::newRow("attributes") << u"<img alt='' src='?a=1&amp;b=2' style='color: red'/>"_s
                                    << QStringList{u"alt[] "_s, u"src[?a=1&amp;b=2] ?a=1&b=2"_s};
        QTest::newRow("lines of <pre>") << u"<pre>a\n\n  b &amp; c</pre>"_s
                                        << QStringList{u"[a] a"_s, u"[  b &amp; c]   b & c"_s};
        QTest::newRow("programs and styles")
                << u"<input onclick='a()' value='x'/>"_s << QStringList{u"value[x] x"_s};
    }
    void editablePieces()
    {
        QFETCH(QString, html);
        QFETCH(QStringList, pieces);
        QCOMPARE(Written(html).pieces(), pieces);
    }

    // Also what is only shown in part is edited as a whole.
    void editableLongValue()
    {
        const QString file = "data:,"_L1 + QString(200, u'x');
        QCOMPARE(Written(u"<img src='%1'/>"_s.arg(file)).pieces(),
                 QStringList{u"src[%1] %2"_s.arg(file.first(60), file)});
    }

    void programsAreNotEdited()
    {
        Written written(u"<script>a()</script><style>b</style><svg><style>c</style><text>d</text>"
                        "</svg>"_s);
        for (const QString &name : {u"script"_s, u"style"_s, u"svg"_s})
            written.open(written.page.find(name), FoldKind::Contents);
        for (const int id : written.page.ids()) {
            if (written.page.node(id)->name == u"style")
                written.open(id, FoldKind::Contents);
        }
        QCOMPARE(written.pieces(), QStringList{u"[d] d"_s});
    }

    void openPartOfTheWrappers()
    {
        Written written(u"<div><div><div><p>a</p></div></div></div>"_s);
        const int outer = written.page.find(u"div"_s);
        const int middle = written.tree.node(outer)->children.first();
        const int inner = written.tree.node(middle)->children.first();
        written.open(middle, FoldKind::Wrapper);
        written.open(inner, FoldKind::Wrapper);
        QCOMPARE(written.text(),
                 u"[+ Show <div> around this]\n[- Hide 2 <div> around this]\n<div>\n  <div>\n"
                 "    <p>a</p>\n  </div>\n</div>\n"_s);
    }

    void aChangedWrapperIsNeverHidden()
    {
        Written written(u"<div><div style='padding: 9px'><div><p>a</p></div></div></div>"_s);
        const int outer = written.page.find(u"div"_s);
        const int middle = written.tree.node(outer)->children.first();
        written.state.changed.insert(middle);
        QCOMPARE(written.text(),
                 u"[+ Show <div> around this]\n<div style=\"padding: 9px\">\n"
                 "  [+ Show <div> around this]\n  <p>a</p>\n</div>\n"_s);
        QCOMPARE(written.writer.all().at(2).changed, true);
        QCOMPARE(written.writer.all().at(1).changed, false);
    }

    void missingChildren()
    {
        Written written(u"<p>a</p>"_s);
        for (const FakePage::Event &event : written.page.insert(written.page.find(u"body"_s), 0,
                                                                u"<ul><li/><li/></ul>"_s, false)) {
            written.tree.handleEvent(event.method, event.params);
        }
        QCOMPARE(written.text(), u"<ul>\n  [+ Show what is inside]\n</ul>\n<p>a</p>\n"_s);
    }

    void rowsPointAtElements()
    {
        Written written(u"<p>a<b>c</b></p><!--x--><x-a><shadow-root mode='open'>s</shadow-root>"
                        "</x-a>"_s);
        QList<int> elements;
        for (const SourceRow &row : written.writer.all())
            elements.append(row.element);
        const int body = written.page.find(u"body"_s);
        const int p = written.page.find(u"p"_s);
        const int host = written.page.find(u"x-a"_s);
        QCOMPARE(elements,
                 QList<int>({body, p, p, written.page.find(u"b"_s), p,
                             written.page.findText(u"x"_s), host, host, host, body}));
    }

    void noDocument()
    {
        const DomTree tree;
        const SourceState state;
        QVERIFY(SourceWriter(tree, state).all().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestSourceLines)
#include "tst_sourcelines.moc"
