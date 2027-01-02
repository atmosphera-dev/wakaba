// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fakepage.h"
#include "htmltext.h"

#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestHtmlText : public QObject
{
    Q_OBJECT

private:
    using Edit = HtmlText::Edit;

    // The first element with this name, or the first text with this in it.
    static int element(const HtmlText &html, const QString &name)
    {
        for (int i = 0; i < html.nodes().size(); ++i) {
            if (html.nodes().at(i).type == DomNode::Element && html.nodes().at(i).name == name)
                return i;
        }
        return -1;
    }
    static int text(const HtmlText &html, const QString &part)
    {
        for (int i = 0; i < html.nodes().size(); ++i) {
            if (html.nodes().at(i).type == DomNode::Text && html.nodes().at(i).value.contains(part))
                return i;
        }
        return -1;
    }
    static QByteArray written(const HtmlText &html, HtmlText::Range place)
    {
        return html.text().sliced(place.from, place.size());
    }

private slots:
    void places()
    {
        const HtmlText html(
                "<!doctype html>\n<html lang=en><!-- c --><head><title>A &amp; B</title>"
                "</head><body class='x y' hidden><p>One<br/>two<svg viewbox='0 0 1 1'>"
                "<lineargradient xlink:href=\"#a\"/></svg></body></html>");
        QVERIFY(html.isReadable());
        QCOMPARE(html.nodes().first().name, u"html"_s);
        const auto &root = html.nodes().at(element(html, u"html"_s));
        QCOMPARE(written(html, root.place), "<html lang=en>"_ba);
        QCOMPARE(written(html, root.attributes.first().place), "lang=en"_ba);
        QCOMPARE(written(html, root.attributes.first().written), "en"_ba);
        const auto &body = html.nodes().at(element(html, u"body"_s));
        QCOMPARE(written(html, body.attributes.at(0).written), "'x y'"_ba);
        QCOMPARE(written(html, body.attributes.at(1).place), "hidden"_ba);
        QVERIFY(body.attributes.at(1).written.isEmpty());
        QCOMPARE(html.nodes().at(text(html, u"A & B"_s)).place.size(), 9);
        QCOMPARE(html.nodes().at(element(html, u"svg"_s)).attributes.first().name, u"viewBox"_s);
        const auto &gradient = html.nodes().at(element(html, u"linearGradient"_s));
        QCOMPARE(gradient.attributes.first().name, u"xlink:href"_s);
    }

    void withEdits_data()
    {
        QTest::addColumn<QByteArray>("html");
        QTest::addColumn<QString>("where");
        QTest::addColumn<QString>("attribute");
        QTest::addColumn<QString>("value");
        QTest::addColumn<QByteArray>("result");

        const auto none = QString();
        QTest::newRow("text") << "<h1>How  it &quot;forms&quot;</h1>\n<p>x"_ba << u"How"_s << none
                              << u"Why  it \"forms\""_s
                              << "<h1>Why  it &quot;forms&quot;</h1>\n<p>x"_ba;
        QTest::newRow("text that looks like a tag")
                << "<p>x</p>"_ba << u"x"_s << none << u"</p><script>"_s
                << "<p>&lt;/p>&lt;script></p>"_ba;
        QTest::newRow("no text left")
                << "<p>x</p><p>y"_ba << u"x"_s << none << u""_s << "<p></p><p>y"_ba;
        QTest::newRow("title") << "<title>a</title>"_ba << u"a"_s << none << u"a < b & c"_s
                               << "<title>a &lt; b &amp; c</title>"_ba;
        QTest::newRow("style") << "<style>p > b { color: red }</style>"_ba << u"color"_s << none
                               << u"p > b { color: blue }"_s
                               << "<style>p > b { color: blue }</style>"_ba;
        QTest::newRow("behind a mark for the order of bytes")
                << "\xef\xbb\xbf<p>x"_ba << u"x"_s << none << u"y"_s << "\xef\xbb\xbf<p>y"_ba;
        QTest::newRow("value") << "<p title = \"a &amp; b\" id=c>"_ba << u"<p"_s << u"title"_s
                               << u"a & \"c\""_s << "<p title = \"a &amp; &quot;c&quot;\" id=c>"_ba;
        QTest::newRow("single quotes") << "<p title='a'>"_ba << u"<p"_s << u"title"_s << u"it's"_s
                                       << "<p title='it&#39;s'>"_ba;
        QTest::newRow("no quotes")
                << "<p title=a>"_ba << u"<p"_s << u"title"_s << u"b"_s << "<p title=b>"_ba;
        QTest::newRow("quotes needed") << "<p title=a id=b>"_ba << u"<p"_s << u"title"_s << u"b c"_s
                                       << "<p title=\"b c\" id=b>"_ba;
        QTest::newRow("no value before") << "<input disabled value>"_ba << u"<input"_s << u"value"_s
                                         << u"7"_s << "<input disabled value=\"7\">"_ba;
        QTest::newRow("new one") << "<p>x"_ba << u"<p"_s << u"style"_s << u"color: red"_s
                                 << "<p style=\"color: red\">x"_ba;
        QTest::newRow("new one behind others")
                << "<br class=a />"_ba << u"<br"_s << u"style"_s << u"top: 0"_s
                << "<br class=a style=\"top: 0\" />"_ba;
        QTest::newRow("new one, closed by itself")
                << "<br/>"_ba << u"<br"_s << u"id"_s << u"a"_s << "<br id=\"a\"/>"_ba;
        QTest::newRow("capitals") << "<P ID=a>x</P>"_ba << u"<p"_s << u"id"_s << u"b"_s
                                  << "<P ID=b>x</P>"_ba;
        // The browser shows it above the table. In the text it stays where it is.
        QTest::newRow("moved") << "<table>a<tr>b</table>"_ba << u"a"_s << none << u"c"_s
                               << "<table>c<tr>b</table>"_ba;
        QTest::newRow("style of a drawing")
                << "<svg><style>a &amp; b</style></svg>"_ba << u"a & b"_s << none << u"a & c"_s
                << "<svg><style>a &amp; c</style></svg>"_ba;
        QTest::newRow("name with other letters") << "<X-\xc3\x84 id=a>"_ba << u"<x-\u00c4"_s
                                                 << u"id"_s << u"b"_s << "<X-\xc3\x84 id=b>"_ba;
        QTest::newRow("in a template") << "<template><p>x</p></template>"_ba << u"x"_s << none
                                       << u"y"_s << "<template><p>y</p></template>"_ba;
    }
    void withEdits()
    {
        QFETCH(QByteArray, html);
        QFETCH(QString, where);
        QFETCH(QString, attribute);
        QFETCH(QString, value);
        const HtmlText page(html);
        const int node =
                where.startsWith(u'<') ? element(page, where.sliced(1)) : text(page, where);
        QVERIFY(page.canChange(node, attribute));
        const auto result = page.withEdits({{node, attribute, value}});
        QVERIFY(result);
        QTEST(*result, "result");
    }

    void severalAtOnce()
    {
        const HtmlText page("<p class=a title='b' hidden>one</p>\n<p>two");
        const int first = element(page, u"p"_s);
        QCOMPARE(page.withEdits({{text(page, u"two"_s), {}, u"2"_s},
                                 {first, u"style"_s, u"top: 0"_s},
                                 {first, u"id"_s, u"c"_s},
                                 {first, u"hidden"_s, std::nullopt},
                                 {first, u"class"_s, u"long name"_s},
                                 {text(page, u"one"_s), {}, u"1"_s}}),
                 "<p class=\"long name\" title='b' style=\"top: 0\" id=\"c\">1</p>\n<p>2"_ba);
        QCOMPARE(page.withEdits({}), page.text());
        // Both belong behind "hidden".
        QCOMPARE(page.withEdits({{first, u"style"_s, u"top: 0"_s}, {first, u"hidden"_s, u"x"_s}}),
                 "<p class=a title='b' hidden=\"x\" style=\"top: 0\">one</p>\n<p>two"_ba);
        // One goes where the other gets its value.
        const HtmlText two("<p a b>");
        const Edit gone{element(two, u"p"_s), u"b"_s, std::nullopt};
        const Edit set{element(two, u"p"_s), u"a"_s, u"x"_s};
        QCOMPARE(two.withEdits({gone, set}), "<p a=\"x\">"_ba);
        QCOMPARE(two.withEdits({set, gone}), "<p a=\"x\">"_ba);
        QCOMPARE(page.withEdits({{first, u"title"_s, std::nullopt}}),
                 "<p class=a hidden>one</p>\n<p>two"_ba);
    }

    // It would be another page.
    void refused_data()
    {
        QTest::addColumn<QByteArray>("html");
        QTest::addColumn<QString>("where");
        QTest::addColumn<QString>("value");

        QTest::newRow("end of a style") << "<style>a</style>"_ba << u"a"_s << u"</style><p>"_s;
        QTest::newRow("where the browser moves it")
                << "<table> <tr><td>x</table>"_ba << u" "_s << u"y"_s;
        QTest::newRow("first new line of <pre>") << "<pre>a</pre>"_ba << u"a"_s << u"\na"_s;
        // The browser had to put it together.
        QTest::newRow("from two places") << "<p>a</b>b"_ba << u"ab"_s << u"abc"_s;
    }
    void refused()
    {
        QFETCH(QByteArray, html);
        QFETCH(QString, where);
        QFETCH(QString, value);
        const HtmlText page(html);
        const int node = text(page, where);
        QVERIFY(node > 0);
        QCOMPARE(page.withEdits({{node, {}, value}}), std::nullopt);
    }

    // The children would be HTML then, with the same names.
    void otherKindOfChildren()
    {
        const HtmlText page("<math><annotation-xml encoding=\"application/xml\"><a>x</a>"
                            "</annotation-xml></math>");
        const int node = element(page, u"annotation-xml"_s);
        QVERIFY(page.withEdits({{node, u"encoding"_s, u"text/plain"_s}}));
        QCOMPARE(page.withEdits({{node, u"encoding"_s, u"text/html"_s}}), std::nullopt);
    }

    // What isn't in the text has no place.
    void noPlace()
    {
        const HtmlText page("<p><b id=a>one<p>two</b>");
        QVERIFY(!page.canChange(element(page, u"body"_s), u"class"_s));
        // One tag, and two elements.
        QVERIFY(!page.canChange(element(page, u"b"_s), u"id"_s));
        QVERIFY(page.canChange(text(page, u"one"_s)));
        QVERIFY(!page.canChange(0) && !page.canChange(-1) && !page.canChange(1000));
        QVERIFY(!page.canChange(element(page, u"p"_s)));
        QCOMPARE(page.withEdits({{text(page, u"one"_s), {}, u"1"_s}, {0, {}, u"2"_s}}),
                 std::nullopt);

        const HtmlText twice("<body class=a><p>x<body class=b id=c>");
        const int body = element(twice, u"body"_s);
        QVERIFY(twice.canChange(body, u"class"_s));
        QVERIFY(!twice.canChange(body, u"id"_s));
    }

    void notUtf8()
    {
        const HtmlText page("<p>\xe4sche");
        QVERIFY(!page.isReadable());
        QVERIFY(!page.canChange(1));
        QCOMPARE(page.withEdits({}), std::nullopt);
        DomTree tree;
        tree.setDocument(FakePage(u"<p>x</p>"_s).document());
        QVERIFY(page.pairedWith(tree).isEmpty());
        QVERIFY(HtmlText("").isReadable());
    }

    void pairs()
    {
        const QString html = u"<!DOCTYPE html>\n<html><head><title>A</title></head><body>\n"
                             "<!-- c --><p class=\"a\">One<b>two</b></p><p>One</p>"
                             "<template><i>in</i></template>\n</body></html>"_s;
        const FakePage fake(html);
        DomTree tree;
        tree.setDocument(fake.document());
        const HtmlText page(html.toUtf8());
        const auto pairs = page.pairedWith(tree);
        for (const QString &name :
             {u"html"_s, u"title"_s, u"body"_s, u"p"_s, u"b"_s, u"template"_s, u"i"_s}) {
            QCOMPARE(pairs.value(fake.find(name)).node, element(page, name));
            QVERIFY(pairs.value(fake.find(name)).otherAttributes.isEmpty());
        }
        QCOMPARE(pairs.value(fake.findText(u"two"_s)).node, text(page, u"two"_s));
        QCOMPARE(pairs.value(fake.findText(u"in"_s)).node, text(page, u"in"_s));
        // Everything but <!doctype>.
        QCOMPARE(pairs.size(), fake.ids().size() - 2);
    }

    // As after a script.
    void pairsOfAnotherPage()
    {
        const HtmlText page("<html><head></head><body><h1>A</h1><p>same</p><p>same</p>"
                            "<p>once</p><p id=\"x\" title=\"a\">B</p></body></html>");
        const FakePage fake(u"<html><head></head><body><div>new</div><h1>A</h1><p>same</p>"
                            "<p>same</p><p>once</p><p id=\"x\" title=\"b\">C</p></body></html>"_s);
        DomTree tree;
        tree.setDocument(fake.document());
        auto pairs = page.pairedWith(tree);
        QCOMPARE(pairs.value(fake.find(u"h1"_s)).node, element(page, u"h1"_s));
        QCOMPARE(pairs.value(fake.findText(u"A"_s)).node, text(page, u"A"_s));
        QVERIFY(!pairs.contains(fake.find(u"div"_s)));
        QVERIFY(!pairs.contains(fake.findText(u"new"_s)));
        // Both are there, and equal.
        QVERIFY(pairs.contains(fake.findText(u"same"_s)));

        // One of three is new, and nobody knows which. What is equal as a whole is known.
        const HtmlText list("<html><head></head><body><ul><li>a</li><li>a</li><li><b>c</b></li>"
                            "</ul></body></html>");
        const FakePage longer(u"<html><head></head><body><ul><li>a</li><li>a</li><li>a</li>"
                              "<li><b>c</b></li></ul></body></html>"_s);
        tree.setDocument(longer.document());
        pairs = list.pairedWith(tree);
        QVERIFY(!pairs.contains(longer.findText(u"a"_s)));
        QCOMPARE(pairs.value(longer.findText(u"c"_s)).node, text(list, u"c"_s));
        QCOMPARE(pairs.value(longer.find(u"b"_s)).node, element(list, u"b"_s));

        // One has gone, and another one has come.
        const FakePage replaced(u"<html><head></head><body><ul><li>a</li><li>new</li>"
                                "<li><b>c</b></li></ul></body></html>"_s);
        tree.setDocument(replaced.document());
        const HtmlText before("<html><head></head><body><ul><li>a</li><li><b>c</b></li>"
                              "<li>old</li></ul></body></html>");
        pairs = before.pairedWith(tree);
        QCOMPARE(pairs.value(replaced.findText(u"a"_s)).node, text(before, u"a"_s));
        QCOMPARE(pairs.value(replaced.find(u"b"_s)).node, element(before, u"b"_s));
        const int come = replaced.findText(u"new"_s);
        QVERIFY(!pairs.contains(come) && !pairs.contains(replaced.node(come)->parent->id));

        // The same elements, and something else about them.
        const FakePage other(u"<html class=\"js\"><head></head><body><h1>A</h1><p>same</p>"
                             "<p>same</p><p>once</p><p id=\"x\" title=\"b\">B</p></body></html>"_s);
        tree.setDocument(other.document());
        pairs = page.pairedWith(tree);
        QCOMPARE(pairs.value(other.find(u"html"_s)).otherAttributes, QStringList{u"class"_s});
        const int changed = other.node(other.findText(u"B"_s))->parent->id;
        QCOMPARE(pairs.value(changed).otherAttributes, QStringList{u"title"_s});
        QCOMPARE(pairs.size(), page.nodes().size());
    }
};

QTEST_GUILESS_MAIN(TestHtmlText)
#include "tst_htmltext.moc"
