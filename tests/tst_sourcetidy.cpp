// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sourcetidy.h"

#include "fakepage.h"

#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestSourceTidy : public QObject
{
    Q_OBJECT

private:
    static DomNode element(const QString &name, bool svg = false)
    {
        DomNode node;
        node.id = 1;
        node.type = DomNode::Element;
        node.name = name;
        node.svg = svg;
        return node;
    }

private slots:
    void folds_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<bool>("folds");
        for (const char *name : {"head", "script", "style", "svg", "noscript", "template"})
            QTest::newRow(name) << QString::fromLatin1(name) << true;
        for (const char *name : {"body", "p", "div", "iframe", "header", "img", "path"})
            QTest::newRow(name) << QString::fromLatin1(name) << false;
    }

    void folds()
    {
        QFETCH(QString, name);
        QFETCH(bool, folds);
        QCOMPARE(foldsAtFirst(element(name)), folds);
    }

    void foldsOtherNodes()
    {
        DomNode node;
        node.type = DomNode::Comment;
        QCOMPARE(foldsAtFirst(node), true);
        node.type = DomNode::Text;
        QCOMPARE(foldsAtFirst(node), false);
        node.type = DomNode::Document;
        QCOMPARE(foldsAtFirst(node), false);
        node.link = DomNode::FrameDocument;
        QCOMPARE(foldsAtFirst(node), true);
    }

    void words_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("words");
        QTest::newRow("only words") << u"a b"_s << u"a b"_s;
        QTest::newRow("spaces around") << u" \n a  b\t"_s << u"a  b"_s;
        QTest::newRow("only spaces") << u" \n "_s << QString();
        QTest::newRow("nothing") << QString() << QString();
        QTest::newRow("no-break space") << u"\u00a0"_s << u"\u00a0"_s;
    }
    void words()
    {
        QFETCH(QString, text);
        QFETCH(QString, words);
        const auto [start, length] = wordsIn(text);
        QCOMPARE(text.sliced(start, length), words);
    }

    void editableAttributes()
    {
        for (const QString &name : {u"href"_s, u"class"_s, u"title"_s, u"data-style"_s})
            QVERIFY2(isEditableAttribute(name), qPrintable(name));
        for (const QString &name : {u"style"_s, u"onclick"_s, u"onLoad"_s})
            QVERIFY2(!isEditableAttribute(name), qPrintable(name));
    }

    void wrappers_data()
    {
        QTest::addColumn<QString>("html");
        QTest::addColumn<bool>("wraps");
        QTest::newRow("one element") << u"<div><p>a</p></div>"_s << true;
        QTest::newRow("span") << u"<span><b>a</b></span>"_s << true;
        QTest::newRow("another wrapper") << u"<div><div>a</div></div>"_s << true;
        QTest::newRow("spaces around it") << u"<div>\n <p>a</p>\n</div>"_s << true;
        QTest::newRow("with attributes") << u"<div class='x'><p>a</p></div>"_s << true;
        QTest::newRow("text") << u"<div>a</div>"_s << false;
        QTest::newRow("text and an element") << u"<div>a<p>b</p></div>"_s << false;
        QTest::newRow("no-break space") << u"<div>&#160;<p>b</p></div>"_s << false;
        QTest::newRow("two elements") << u"<div><p>a</p><p>b</p></div>"_s << false;
        QTest::newRow("a comment too") << u"<div><!--c--><p>b</p></div>"_s << false;
        QTest::newRow("empty") << u"<div></div>"_s << false;
        QTest::newRow("shadow root")
                << u"<div><shadow-root mode='open'><i/></shadow-root><p>a</p></div>"_s << false;
        QTest::newRow("browser's shadow root")
                << u"<div><shadow-root mode='user-agent'><i/></shadow-root><p>a</p></div>"_s
                << true;
        QTest::newRow("other tag") << u"<section><p>a</p></section>"_s << false;
    }

    void wrappers()
    {
        QFETCH(QString, html);
        QFETCH(bool, wraps);
        const FakePage page(u"<!DOCTYPE html><html><body>"_s + html + u"</body></html>"_s);
        DomTree tree;
        tree.setDocument(page.document());
        const int id = tree.node(page.find(u"body"_s))->children.first();
        QCOMPARE(isWrapper(tree, *tree.node(id)), wraps);
    }

    void shownAttributes()
    {
        for (const char *name : {"href", "src", "alt", "style", "type", "placeholder", "value"})
            QVERIFY2(isShownAttribute(element(u"a"_s), QString::fromLatin1(name)), name);
        for (const char *name : {"class", "id", "data-src", "onclick", "srcset", "aria-label"})
            QVERIFY2(!isShownAttribute(element(u"a"_s), QString::fromLatin1(name)), name);
        DomNode path = element(u"path"_s);
        path.svg = true;
        QVERIFY(isShownAttribute(path, u"stroke-width"_s));
    }

    void shownPartOfAValue()
    {
        const DomNode link = element(u"a"_s);
        DomNode path = element(u"path"_s);
        path.svg = true;
        const QString text(500, u'x');
        const QString file = "data:image/png;base64,"_L1 + text;
        QCOMPARE(shownLength(link, {u"href"_s, text.first(160)}), 160);
        QCOMPARE(shownLength(link, {u"href"_s, text}), 60);
        QCOMPARE(shownLength(link, {u"src"_s, file}), 60);
        QCOMPARE(shownLength(link, {u"style"_s, text}), 500);
        QCOMPARE(shownLength(path, {u"d"_s, text}), 500);
        QCOMPARE(shownLength(path, {u"href"_s, file}), 60);
    }

    void whiteSpaceAndRawText()
    {
        QVERIFY(keepsWhiteSpace(element(u"pre"_s)));
        QVERIFY(keepsWhiteSpace(element(u"textarea"_s)));
        QVERIFY(keepsWhiteSpace(element(u"script"_s)));
        QVERIFY(!keepsWhiteSpace(element(u"p"_s)));
        QVERIFY(holdsRawText(element(u"script"_s)));
        QVERIFY(holdsRawText(element(u"style"_s)));
        QVERIFY(!holdsRawText(element(u"pre"_s)));
        // In a picture, these are written like any other element.
        QVERIFY(!holdsRawText(element(u"style"_s, true)));
    }

    void voidElements()
    {
        QVERIFY(isVoid(element(u"img"_s)));
        QVERIFY(isVoid(element(u"br"_s)));
        QVERIFY(!isVoid(element(u"p"_s)));
        QVERIFY(!isVoid(element(u"link"_s, true)));
    }

    void singleSpaces()
    {
        QCOMPARE(withSingleSpaces(u"a b"_s), u"a b"_s);
        QCOMPARE(withSingleSpaces(u"\n  a \t\r\n b  "_s), u" a b "_s);
        QCOMPARE(withSingleSpaces(u"a\u00a0\u00a0b"_s), u"a\u00a0\u00a0b"_s);
        QCOMPARE(withSingleSpaces({}), QString());
        QVERIFY(isWhiteSpace(u" \n\t"_s));
        QVERIFY(isWhiteSpace({}));
        QVERIFY(!isWhiteSpace(u"\u00a0"_s));
    }

    void typed_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("typed");
        QTest::addColumn<QString>("result");
        QTest::newRow("plain") << u"Hot lava"_s << u"Hot, lava"_s << u"Hot, lava"_s;
        // Line breaks elsewhere stay.
        QTest::newRow("end") << u"one\n  two"_s << u"one twos"_s << u"one\n  twos"_s;
        QTest::newRow("start") << u"one\n  two"_s << u"One two"_s << u"One\n  two"_s;
        QTest::newRow("the space itself") << u"one\n  two"_s << u"onetwo"_s << u"onetwo"_s;
        QTest::newRow("both sides of it") << u"a\n b"_s << u"c d"_s << u"c d"_s;
        QTest::newRow("same letters") << u"aa"_s << u"aaa"_s << u"aaa"_s;
        QTest::newRow("nothing") << u"a  b"_s << QString() << QString();
        QTest::newRow("into nothing") << QString() << u"a"_s << u"a"_s;
        QTest::newRow("unchanged") << u"a \n b"_s << u"a b"_s << u"a \n b"_s;
    }
    void typed()
    {
        QFETCH(QString, text);
        QFETCH(QString, typed);
        QTEST(withTyped(text, typed), "result");
    }

    void addresses()
    {
        QVERIFY(isAddressAttribute(u"href"_s));
        QVERIFY(isAddressAttribute(u"src"_s));
        QVERIFY(!isAddressAttribute(u"alt"_s));
        for (const QString &text : {u"https://"_s, u"http:"_s, u" HTTPS:/ "_s, u"https:///"_s})
            QVERIFY2(isBareScheme(text), qPrintable(text));
        for (const QString &text : {u""_s, u"https"_s, u"https://a"_s, u"ftp://"_s, u"/"_s})
            QVERIFY2(!isBareScheme(text), qPrintable(text));
    }

    // One letter stays one letter.
    void lettersAsTyped()
    {
        QCOMPARE(asTyped(u" a\tb "_s), u"\u00a0a b\u00a0"_s);
        QCOMPARE(asTyped(u" "_s), u"\u00a0"_s);
        QCOMPARE(asTyped({}), QString());
        QCOMPARE(asTyped(u"a & b"_s), u"a & b"_s);
    }

    void escapes()
    {
        QCOMPARE(escapedText(u"1 < 2 && \"3\" > 2\u00a0!"_s),
                 u"1 &lt; 2 &amp;&amp; \"3\" &gt; 2&nbsp;!"_s);
        QCOMPARE(escapedAttribute(u"a=\"b\"&c"_s), u"a=&quot;b&quot;&amp;c"_s);
    }

    void labels()
    {
        QCOMPARE(foldLabel(element(u"svg"_s)), u"<svg> picture code"_s);
        QCOMPARE(wrapperLabel({u"div"_s}), u"<div> around this"_s);
        QCOMPARE(wrapperLabel({u"div"_s, u"div"_s, u"div"_s}), u"3 <div> around this"_s);
        QCOMPARE(wrapperLabel({u"div"_s, u"span"_s, u"div"_s}),
                 u"3 <div> and <span> around this"_s);
    }
};

QTEST_GUILESS_MAIN(TestSourceTidy)
#include "tst_sourcetidy.moc"
