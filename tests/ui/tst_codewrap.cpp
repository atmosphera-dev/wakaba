// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// How many lines a piece of code takes, against the Text item that draws it.

#include "codewrap.h"

#include <QFontDatabase>
#include <QJSEngine>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QRandomGenerator>
#include <QTest>
#include <QtQml/qqmlextensionplugin.h>

#include <memory>

Q_IMPORT_QML_PLUGIN(Wakaba_UiPlugin)

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestCodeWrap : public QObject
{
    Q_OBJECT

private:
    QQmlEngine m_engine;
    std::unique_ptr<QObject> m_line;
    std::unique_ptr<CodeWrap> m_wrap;

    static QVariantMap span(const QString &kind, const QString &text)
    {
        return {{u"kind"_s, kind}, {u"text"_s, text}};
    }
    static QList<CodeSpan> codeOf(const QVariantList &spans)
    {
        QList<CodeSpan> code;
        for (const QVariant &value : spans) {
            const QString kind = value.toMap().value(u"kind"_s).toString();
            const bool strong = kind == u"tag" || kind == u"attribute";
            code.append(
                    {value.toMap().value(u"text"_s).toString(), strong, strong || kind == u"fold"});
        }
        return code;
    }
    // What the Text item in a row shows.
    int drawnLines(const QVariantList &spans, double width)
    {
        m_line->setProperty("spans", spans);
        m_line->setProperty("width", width);
        return m_line->property("lineCount").toInt();
    }
    void compare(const QVariantList &spans, double width)
    {
        const CodeWrap::Measured code = m_wrap->measure(codeOf(spans));
        const int drawn = drawnLines(spans, width);
        QString text;
        for (const QVariant &value : spans)
            text += u'[' + value.toMap().value(u"text"_s).toString() + u']';
        const QByteArray what = "at " + QByteArray::number(width) + ": "
                + QString::fromLatin1(text.toUtf8().toPercentEncoding(" <>=\"'/[]")).toLatin1();
        QVERIFY2(m_wrap->lineCount(code, width) == drawn,
                 qPrintable(u"%1 lines, drawn %2, by Qt %3, %4 %5"_s
                                    .arg(m_wrap->lineCount(code, width))
                                    .arg(drawn)
                                    .arg(m_wrap->lineCountByQt(shownSpans(codeOf(spans)), width))
                                    .arg(code.isForQt() ? "by Qt" : "counted")
                                    .arg(QString::fromLatin1(what))));
    }

private slots:
    void initTestCase()
    {
        QQmlComponent component(&m_engine);
        component.setData(R"(
            import QtQuick
            import Wakaba.Ui
            import "qrc:/qt/qml/Wakaba/Ui/SourceMarkup.js" as SourceMarkup
            CodeText {
                property var spans: []
                textFormat: Text.StyledText
                wrapMode: Text.Wrap
                text: SourceMarkup.lineMarkup(spans, { tag: "#086453", attribute: "#964306" })
            })",
                          QUrl(u"qrc:/line.qml"_s));
        m_line.reset(component.create());
        QVERIFY2(m_line, qPrintable(component.errorString()));
        m_wrap = std::make_unique<CodeWrap>(m_line->property("font").value<QFont>());
        // Otherwise only Qt itself would be compared with Qt.
        QVERIFY(m_wrap->letterWidth() > 0);
        QVERIFY(!m_wrap->measure({{u"<p>Grüße, Привет, 100%</p>"_s}}).isForQt());
    }

    void shownText_data()
    {
        QTest::addColumn<QList<CodeSpan>>("spans");
        QTest::addColumn<QString>("text");
        const QString nbsp(QChar::Nbsp);
        const QString end(QChar(QChar::LineSeparator));
        QTest::newRow("plain") << QList<CodeSpan>{{u"a b"_s}} << u"a b"_s;
        QTest::newRow("run") << QList<CodeSpan>{{u"a   b"_s}} << u"a"_s + nbsp + nbsp + u" b"_s;
        QTest::newRow("indent") << QList<CodeSpan>{{u"  b"_s}} << nbsp + u" b"_s;
        QTest::newRow("tab") << QList<CodeSpan>{{u"\tb"_s}} << nbsp + nbsp + nbsp + u" b"_s;
        QTest::newRow("one before") << QList<CodeSpan>{{u" b"_s}} << u"b"_s;
        QTest::newRow("one after") << QList<CodeSpan>{{u"b "_s}} << u"b"_s;
        QTest::newRow("lines") << QList<CodeSpan>{{u"a\nb\r\nc"_s}}
                               << u"a"_s + end + u'b' + end + u'c';
        QTest::newRow("tags") << QList<CodeSpan>{{u"<a"_s, true, true}, {u" b"_s, true, true}}
                              << u"<a b"_s;
        QTest::newRow("before a tag")
                << QList<CodeSpan>{{u"a "_s}, {u"<b"_s, true, true}} << u"a <b"_s;
        QTest::newRow("on both sides of a tag")
                << QList<CodeSpan>{{u"a "_s}, {u" b"_s, true, true}} << u"a b"_s;
        QTest::newRow("other white space") << QList<CodeSpan>{{u"a"_s + nbsp + u"b"_s}} << u"a b"_s;
    }

    void shownText()
    {
        QFETCH(QList<CodeSpan>, spans);
        QString shown;
        for (const CodeSpan &span : shownSpans(spans))
            shown += span.text;
        QTEST(shown, "text");
    }

    void lines_data()
    {
        QTest::addColumn<QVariantList>("spans");
        const auto row = [](const char *name, const QVariantList &spans) {
            QTest::newRow(name) << spans;
        };
        row("nothing", {});
        row("empty", {span(u"text"_s, {})});
        row("space", {span(u"text"_s, u" "_s)});
        row("words", {span(u"text"_s, u"Deep down it is hot and things melt."_s)});
        row("element",
            {span(u"tag"_s, u"<a"_s), span(u"attribute"_s, u" href=\"/wiki/Magma\""_s),
             span(u"fold"_s, u" +2"_s), span(u"tag"_s, u">"_s), span(u"text"_s, u"Magma & lava"_s),
             span(u"tag"_s, u"</a>"_s)});
        row("long word", {span(u"text"_s, QString(230, u'x'))});
        row("word after long word", {span(u"text"_s, QString(61, u'x') + u" and more"_s)});
        row("address",
            {span(u"attribute"_s,
                  u" src=\"//upload.example.org/a/b-c_d/File:Mt.%20St?x=1&y=2#z\""_s)});
        row("letters that reach out", {span(u"text"_s, u"100% %20%20%20 a% b %%%%%%%%%%%% 5 %"_s)});
        row("spaces", {span(u"text"_s, u"      a      b          c      "_s)});
        row("only spaces", {span(u"text"_s, QString(90, u' '))});
        row("lines", {span(u"text"_s, u"one\n\n  two three four five six seven\n"_s)});
        row("line that starts with a dot", {span(u"text"_s, u"a\n.b /c\n/d\n!"_s)});
        row("tabs", {span(u"text"_s, u"\t\tif (a) {\t// b"_s)});
        row("Russian", {span(u"text"_s, u"Вулкан - это место, где магма выходит наружу."_s)});
        row("Japanese",
            {span(u"text"_s, u"火山は、地殻の深部にあったマグマが地表に噴き出す場所。"_s)});
        row("Arabic", {span(u"text"_s, u"البركان هو المكان الذي تخرج منه الحمم 123 من الأرض"_s)});
        row("Hindi", {span(u"text"_s, u"ज्वालामुखी पृथ्वी की सतह पर उपस्थित ऐसी दरार"_s)});
        row("emoji",
            {span(u"text"_s,
                  u"Hot 🌋🌋🌋 and 👩‍🔬👩‍🔬 and 🇮🇸🇮🇸🇮🇸 there"_s)});
        row("accents",
            {span(u"text"_s, u"Eyjafjallajo\u0308kull e\u0301te\u0301 na\u0308chste"_s)});
        row("soft hyphens", {span(u"text"_s, u"Vul\u00adkan\u00adaus\u00adbruch Vul\u00adkan"_s)});
        row("no width", {span(u"text"_s, u"abc\u200bdef\u200bghi\u2060jkl\ufeffmno"_s)});
        row("other spaces", {span(u"text"_s, u"a\u00a0b\u2003c\u3000d\u202fe  \u00a0  f"_s)});
        row("dashes",
            {span(u"text"_s, u"1980-1986 - then\u2014and 20\u201330 km\u00b2 \u2192 x"_s)});
        row("markup", {span(u"text"_s, u"&amp; <b>&nbsp;</b> \"quoted\" 'too' <br>"_s)});
        row("arrows of the font", {span(u"text"_s, u"a => b -> c !== d <!-- e --> f www //"_s)});
    }

    // Every width, a pixel at a time.
    void lines()
    {
        QFETCH(QVariantList, spans);
        for (int width = 1; width <= 420; ++width) {
            compare(spans, width);
            if (QTest::currentTestFailed())
                return;
        }
        compare(spans, 77.5);
        compare(spans, 1e5);
    }

    // Pieces that are put together at random, so that all of them meet.
    void anything()
    {
        const QStringList pieces{
                u" "_s,   u"  "_s,     u"\n"_s,     u"-"_s,     u"/"_s,      u"."_s,
                u"a"_s,   u"ab"_s,     u"xyz"_s,    u"Mount"_s, u"\t"_s,     u"="_s,
                u"\""_s,  u"("_s,      u")"_s,      u"&"_s,     u"<"_s,      u">"_s,
                u"%20"_s, u"1,5"_s,    u"\u00a0"_s, u"дом"_s,   u"é"_s,      u"$"_s,
                u"?"_s,   u"!"_s,      u":"_s,      u";"_s,     u"{"_s,      u"}"_s,
                u"火"_s,  u"\u2014"_s, u"@"_s,      u"#"_s,     u"\u2026"_s, u"+"_s};
        const QStringList kinds{u"tag"_s, u"attribute"_s, u"text"_s, u"text"_s, u"fold"_s};
        QRandomGenerator random(11);
        int counted = 0;
        for (int round = 0; round < 4000; ++round) {
            QVariantList spans;
            for (int count = random.bounded(1, 6); count > 0; --count) {
                QString text;
                for (int i = random.bounded(12); i > 0; --i)
                    text += pieces.at(random.bounded(int(pieces.size())));
                spans.append(span(kinds.at(random.bounded(int(kinds.size()))), text));
            }
            counted += !m_wrap->measure(codeOf(spans)).isForQt();
            compare(spans, random.bounded(5, 400));
            if (QTest::currentTestFailed())
                return;
        }
        // Most of it without Qt's help.
        QVERIFY2(counted > 2000, qPrintable(QString::number(counted)));
    }

    // The two ways to count agree.
    void byQt()
    {
        const QList<CodeSpan> spans{{u"Lava comes out of the vent; ash goes up."_s}};
        const CodeWrap::Measured code = m_wrap->measure(spans);
        for (int width = 5; width < 420; width += 3)
            QCOMPARE(m_wrap->lineCount(code, width), m_wrap->lineCountByQt(spans, width));
    }
};

QTEST_MAIN(TestCodeWrap)
#include "tst_codewrap.moc"
