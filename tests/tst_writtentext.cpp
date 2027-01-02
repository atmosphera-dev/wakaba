// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "writtentext.h"

#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestWrittenText : public QObject
{
    Q_OBJECT

private slots:
    void value_data()
    {
        QTest::addColumn<QByteArray>("written");
        QTest::addColumn<int>("kind");
        QTest::addColumn<QString>("value");

        const int text = WrittenText::Text;
        const int quotes = WrittenText::InDoubleQuotes;
        QTest::newRow("nothing") << ""_ba << text << u""_s;
        QTest::newRow("words") << "Hot \xc3\xa4sh \xf0\x9f\x8c\x8b"_ba << text
                               << u"Hot \u00e4sh \U0001f30b"_s;
        QTest::newRow("names") << "a &amp; b &lt;c&gt; &eacute;&nbsp;&hellip;"_ba << text
                               << u"a & b <c> \u00e9\u00a0\u2026"_s;
        QTest::newRow("numbers") << "&#228;&#xE4;&#128;"_ba << text << u"\u00e4\u00e4\u20ac"_s;
        QTest::newRow("without ;") << "&copy 2027 &notit;"_ba << text << u"\u00a9 2027 \u00acit;"_s;
        QTest::newRow("no name") << "AT&T & &nonsense; &"_ba << text << u"AT&T & &nonsense; &"_s;
        QTest::newRow("line ends") << "a\r\nb\rc\nd"_ba << text << u"a\nb\nc\nd"_s;
        QTest::newRow("mark in the middle") << "a\xef\xbb\xbf"
                                               "b&#65279;"_ba
                                            << text << u"a\ufeffb\ufeff"_s;
        QTest::newRow("mark in front") << "\xef\xbb\xbf"
                                          "b"_ba
                                       << text << u"\ufeffb"_s;
        QTest::newRow("raw") << "a &amp; b > c"_ba << int(WrittenText::Raw) << u"a &amp; b > c"_s;
        QTest::newRow("parameters")
                << "?a=1&copy=2&copy;&reg&lt=3"_ba << quotes << u"?a=1&copy=2\u00a9\u00ae&lt=3"_s;
        QTest::newRow("parameters in a text") << "?a=1&copy=2"_ba << text << u"?a=1\u00a9=2"_s;
    }
    void value()
    {
        QFETCH(QByteArray, written);
        QFETCH(int, kind);
        const WrittenText text(written, WrittenText::Kind(kind));
        QTEST(text.value(), "value");
        QCOMPARE(text.withValue(text.value()), written);
    }

    void withValue_data()
    {
        QTest::addColumn<QByteArray>("written");
        QTest::addColumn<int>("kind");
        QTest::addColumn<QString>("value");
        QTest::addColumn<QByteArray>("result");

        const int text = WrittenText::Text;
        QTest::newRow("a word") << "How &eacute;tna &amp; others form"_ba << text
                                << u"How \u00e9tna & others grow"_s
                                << "How &eacute;tna &amp; others grow"_ba;
        QTest::newRow("in front") << "&copy; me"_ba << text << u"All \u00a9 me"_s
                                  << "All &copy; me"_ba;
        QTest::newRow("a letter twice") << "aa"_ba << text << u"aaa"_s << "aaa"_ba;
        QTest::newRow("all") << "old"_ba << text << u"new"_s << "new"_ba;
        QTest::newRow("nothing left") << "old &amp; gone"_ba << text << u""_s << ""_ba;
        QTest::newRow("into nothing") << ""_ba << text << u"new"_s << "new"_ba;
        QTest::newRow("signs") << "x"_ba << text << u"<b>&amp;\u00a0"_s
                               << "&lt;b>&amp;amp;&nbsp;"_ba;
        QTest::newRow("line ends") << "a\r\nb\r\nc"_ba << text << u"a\nB\nc"_s << "a\r\nB\r\nc"_ba;
        // Two of them, and not one.
        QTest::newRow("end of a line behind \\r")
                << "a\rb"_ba << text << u"a\n\nb"_s << "a\n\rb"_ba;
        QTest::newRow("nothing left between") << "\rx\n"_ba << text << u"\n\n"_s << "\n\n"_ba;
        QTest::newRow("\\r itself") << "x"_ba << text << u"\rx"_s << "&#13;x"_ba;
        // What was no name before must not become one.
        QTest::newRow("behind &") << "a & b"_ba << text << u"a &lt; b"_s << "a &amp;lt; b"_ba;
        QTest::newRow("closer to &") << "a & lt;"_ba << text << u"a &lt;"_s << "a &amp;lt;"_ba;
        QTest::newRow("behind a name without ;")
                << "&not x"_ba << text << u"\u00acin; x"_s << "\xc2\xacin; x"_ba;
        QTest::newRow("raw") << "a { color: red }"_ba << int(WrittenText::Raw)
                             << u"a > b { color: red }"_s << "a > b { color: red }"_ba;
        QTest::newRow("double quotes")
                << "a"_ba << int(WrittenText::InDoubleQuotes) << u"a\"'<"_s << "a&quot;'<"_ba;
        QTest::newRow("single quotes")
                << "a"_ba << int(WrittenText::InSingleQuotes) << u"a\"'<"_s << "a\"&#39;<"_ba;
        QTest::newRow("half of a character")
                << "\xf0\x9f\x8c\x8b"_ba << text << u"\U0001f30c"_s << "\xf0\x9f\x8c\x8c"_ba;
    }
    void withValue()
    {
        QFETCH(QByteArray, written);
        QFETCH(int, kind);
        QFETCH(QString, value);
        const auto as = WrittenText::Kind(kind);
        const QByteArray result = WrittenText(written, as).withValue(value);
        QTEST(result, "result");
        QCOMPARE(WrittenText(result, as).value(), value);
    }

    void quotes()
    {
        QCOMPARE(WrittenText::quoted(u"a \"b\" & c"_s), "\"a &quot;b&quot; &amp; c\""_ba);
        QCOMPARE(WrittenText::quoted({}), "\"\""_ba);
        for (const char *value : {"a", "a/b.png", "#top", "100%"})
            QVERIFY(WrittenText::worksWithoutQuotes(QString::fromLatin1(value)));
        for (const char *value : {"", "a b", "a\"", "a'", "a=b", "a>b", "a<b", "a`", "a\nb"})
            QVERIFY(!WrittenText::worksWithoutQuotes(QString::fromLatin1(value)));
    }
};

QTEST_GUILESS_MAIN(TestWrittenText)
#include "tst_writtentext.moc"
