// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "csscolor.h"
#include "stylerows.h"

#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestStyleRows : public QObject
{
    Q_OBJECT

private:
    using Styles = QHash<QString, QString>;
    using Kind = StyleValue::Kind;

    static Styles plain()
    {
        Styles styles{{u"font-size"_s, u"16px"_s},
                      {u"color"_s, u"rgb(0, 0, 0)"_s},
                      {u"background-color"_s, u"rgba(0, 0, 0, 0)"_s},
                      {u"width"_s, u"300px"_s}};
        for (const QString &side : {u"top"_s, u"right"_s, u"bottom"_s, u"left"_s}) {
            styles.insert(u"padding-"_s + side, u"0px"_s);
            styles.insert(u"margin-"_s + side, u"0px"_s);
        }
        for (const QString &corner :
             {u"top-left"_s, u"top-right"_s, u"bottom-right"_s, u"bottom-left"_s}) {
            styles.insert(u"border-%1-radius"_s.arg(corner), u"0px"_s);
        }
        return styles;
    }
    static Styles with(const Styles &changes)
    {
        Styles styles = plain();
        styles.insert(changes);
        return styles;
    }
    static QStringList names(const QList<StyleRow> &rows)
    {
        QStringList names;
        for (const StyleRow &row : rows)
            names.append(row.property);
        return names;
    }

private slots:
    void numbers_data()
    {
        QTest::addColumn<QString>("computed");
        QTest::addColumn<QString>("text");
        QTest::addColumn<double>("number");
        QTest::addColumn<QString>("unit");

        QTest::newRow("whole") << u"48px"_s << u"48px"_s << 48.0 << u"px"_s;
        QTest::newRow("part") << u"17.6px"_s << u"17.6px"_s << 17.6 << u"px"_s;
        QTest::newRow("rounded") << u"33.3333px"_s << u"33.33px"_s << 33.33 << u"px"_s;
        QTest::newRow("negative") << u"-4px"_s << u"-4px"_s << -4.0 << u"px"_s;
        QTest::newRow("nothing left") << u"-0.001px"_s << u"0px"_s << 0.0 << u"px"_s;
        QTest::newRow("percent") << u"50%"_s << u"50%"_s << 50.0 << u"%"_s;
        QTest::newRow("huge") << u"3.35544e+07px"_s << u"33554400px"_s << 33554400.0 << u"px"_s;
    }

    void numbers()
    {
        QFETCH(QString, computed);
        QFETCH(QString, text);
        QFETCH(double, number);
        QFETCH(QString, unit);
        const StyleValue value = readStyleValue(computed);
        QCOMPARE(value.kind, Kind::Number);
        QCOMPARE(value.text, text);
        QCOMPARE(value.number, number);
        QCOMPARE(value.unit, unit);
    }

    void transparent()
    {
        for (const char16_t *computed : {u"rgba(0, 0, 0, 0)", u"rgba(255, 0, 0, 0)"}) {
            const StyleValue color = readStyleValue(computed);
            QCOMPARE(color.kind, Kind::Color);
            QCOMPARE(color.text, u"transparent"_s);
        }
        QCOMPARE(readStyleValue(u"rgba(0, 0, 0, 0)").color, u"#00000000"_s);
        QCOMPARE(readStyleValue(u"rgba(0, 0, 0, 0.01)").text, u"#00000003"_s);
    }

    void otherKinds()
    {
        const StyleValue color = readStyleValue(u"rgba(38, 54, 83, 0.5)");
        QCOMPARE(color.kind, Kind::Color);
        QCOMPARE(color.text, u"#26365380"_s);
        QCOMPARE(color.color, u"#80263653"_s);
        const StyleValue text = readStyleValue(u"calc(50% - 10px)");
        QCOMPARE(text.kind, Kind::Text);
        QCOMPARE(text.text, u"calc(50% - 10px)"_s);
    }

    void plainElement()
    {
        const QStringList always{u"font-size"_s, u"color"_s, u"background-color"_s};
        QCOMPARE(names(styleRows(plain(), {u"width"_s}, {})), always);
        QCOMPARE(names(styleRows(plain(), {}, {})), always + QStringList{u"width"_s});
        const QList<StyleRow> rows = styleRows(plain(), {}, {});
        QCOMPARE(rows[0].value, numberValue(16, u"px"_s));
        QCOMPARE(rows[1].value.kind, Kind::Color);
        QCOMPARE(rows[2].value.text, u"transparent"_s);
        QCOMPARE(rows[2].value.kind, Kind::Color);
        // A changed property stays visible at zero.
        QCOMPARE(names(styleRows(plain(), {u"width"_s}, {u"padding"_s})),
                 always + QStringList{u"padding"_s});
    }

    void sides_data()
    {
        QTest::addColumn<QStringList>("sides");
        QTest::addColumn<QString>("shown");

        QTest::newRow("zero") << QStringList{u"0px"_s, u"0px"_s, u"0px"_s, u"0px"_s} << QString();
        QTest::newRow("same") << QStringList{u"8px"_s, u"8px"_s, u"8px"_s, u"8px"_s} << u"8px"_s;
        QTest::newRow("pairs") << QStringList{u"1px"_s, u"2px"_s, u"1px"_s, u"2px"_s}
                               << u"1px 2px"_s;
        QTest::newRow("three") << QStringList{u"1px"_s, u"2px"_s, u"3px"_s, u"2px"_s}
                               << u"1px 2px 3px"_s;
        QTest::newRow("four") << QStringList{u"1px"_s, u"2px"_s, u"1px"_s, u"4px"_s}
                              << u"1px 2px 1px 4px"_s;
        QTest::newRow("one") << QStringList{u"0px"_s, u"0px"_s, u"5px"_s, u"0px"_s}
                             << u"0px 0px 5px"_s;
    }

    void sides()
    {
        QFETCH(QStringList, sides);
        QFETCH(QString, shown);
        const Styles styles = with({{u"margin-top"_s, sides[0]},
                                    {u"margin-right"_s, sides[1]},
                                    {u"margin-bottom"_s, sides[2]},
                                    {u"margin-left"_s, sides[3]}});
        const QList<StyleRow> rows = styleRows(styles, {u"width"_s}, {});
        QCOMPARE(rows.size(), shown.isEmpty() ? 3 : 4);
        if (!shown.isEmpty()) {
            QCOMPARE(rows[3].property, u"margin"_s);
            QCOMPARE(rows[3].value.text, shown);
            QCOMPARE(rows[3].value.kind, shown.contains(u' ') ? Kind::Text : Kind::Number);
        }
    }

    void automaticMargins()
    {
        const QStringList automatic{u"width"_s, u"margin-left"_s, u"margin-right"_s};
        Styles styles = with({{u"margin-left"_s, u"80px"_s}, {u"margin-right"_s, u"80px"_s}});
        QCOMPARE(styleRows(styles, automatic, {}).size(), 3);
        styles[u"margin-top"_s] = u"20px"_s;
        QCOMPARE(styleValueOf(u"margin"_s, styles, automatic).text, u"20px auto 0px"_s);
    }

    void roundCorners()
    {
        const Styles styles = with({{u"border-top-left-radius"_s, u"4px 8px"_s}});
        QCOMPARE(styleValueOf(u"border-radius"_s, styles, {}).kind, Kind::Text);
    }

    void ellipticalCorners()
    {
        Styles styles = with({});
        for (const auto &corner : {u"top-left"_s, u"top-right"_s,
                                    u"bottom-right"_s, u"bottom-left"_s})
            styles[u"border-%1-radius"_s.arg(corner)] = u"10px 20px"_s;
        QCOMPARE(styleValueOf(u"border-radius"_s, styles, {}).text, u"10px / 20px"_s);
        styles[u"border-top-right-radius"_s] = u"30px 40px"_s;
        styles[u"border-bottom-left-radius"_s] = u"30px 40px"_s;
        QCOMPARE(styleValueOf(u"border-radius"_s, styles, {}).text,
                 u"10px 30px / 20px 40px"_s);
        for (const auto &corner : {u"top-left"_s, u"top-right"_s,
                                    u"bottom-right"_s, u"bottom-left"_s})
            styles[u"border-%1-radius"_s.arg(corner)] = u"calc(10% + 2px) calc(20% + 3px)"_s;
        QCOMPARE(styleValueOf(u"border-radius"_s, styles, {}).text,
                 u"calc(10% + 2px) / calc(20% + 3px)"_s);
    }

    void pieces_data()
    {
        QTest::addColumn<QString>("value");
        QTest::addColumn<QStringList>("texts");
        QTest::newRow("number") << u"48px"_s << QStringList{u"48"_s};
        QTest::newRow("color") << u"rgb(1, 2, 3)"_s << QStringList{u"#010203"_s};
        QTest::newRow("sides") << u"10px 0px 5%"_s << QStringList{u"10"_s, u"0"_s, u"5"_s};
        QTest::newRow("words") << u"10px auto"_s << QStringList{u"10"_s, u"auto"_s};
        QTest::newRow("one thing") << u"calc(50% + 2px)"_s << QStringList{u"calc(50% + 2px)"_s};
        QTest::newRow("corners") << u"5px / 9px"_s << QStringList{u"5px / 9px"_s};
        QTest::newRow("nothing") << QString() << QStringList{QString()};
    }
    void pieces()
    {
        QFETCH(QString, value);
        const StyleValue read = readStyleValue(value);
        const QList<StylePiece> pieces = stylePieces(read);
        QStringList texts;
        for (const StylePiece &piece : pieces)
            texts.append(piece.text);
        QTEST(texts, "texts");
        QCOMPARE(joined(pieces), read.text);
    }

    // The unit stays as long as a number is typed.
    void typedPieces()
    {
        QList<StylePiece> pieces = stylePieces(readStyleValue(u"10px 20px"));
        pieces[1].text = u"-2.5"_s;
        QCOMPARE(joined(pieces), u"10px -2.5px"_s);
        pieces[1].text = u" 2em "_s;
        QCOMPARE(joined(pieces), u"10px 2em"_s);
        QCOMPARE(unitOf(pieces[1]), QString());
        pieces[1].text.clear();
        QCOMPARE(unitOf(pieces[1]), u"px"_s);
    }

    void typedValues()
    {
        const StyleValue blue = colorValue({0, 0, 255});
        QCOMPARE(typedStyleValue(u"#f00"_s, blue), colorValue({255, 0, 0}));
        const StyleValue red = typedStyleValue(u"red"_s, blue);
        QCOMPARE(red.text, u"red"_s);
        QCOMPARE(red.kind, StyleValue::Kind::Color);
        QCOMPARE(red.color, blue.color);
        QCOMPARE(typedStyleValue(u"64px"_s, numberValue(48, u"px"_s)), numberValue(64, u"px"_s));
        QCOMPARE(typedStyleValue(u"2em"_s, numberValue(48, u"px"_s)).kind, StyleValue::Kind::Text);
        QVERIFY(isAsThePageTellsIt(blue));
        QVERIFY(isAsThePageTellsIt(colorValue({0, 0, 0, 0})));
        QVERIFY(isAsThePageTellsIt(numberValue(1, u"px"_s)));
        QVERIFY(!isAsThePageTellsIt(red));
        QVERIFY(!isAsThePageTellsIt({.text = u"2em"_s}));
    }

    void lines()
    {
        const auto line = [](const char16_t *text) { return readStyleLine(QString(text)); };
        QCOMPARE(line(u" Letter-Spacing : 3px ; "), (StyleLine{u"letter-spacing"_s, u"3px"_s}));
        QCOMPARE(line(u"--Mine:a:b"), (StyleLine{u"--Mine"_s, u"a:b"_s}));
        QCOMPARE(line(u"color"), (StyleLine{u"color"_s, {}}));
        QCOMPARE(line(u"color:;"), (StyleLine{u"color"_s, {}}));
        QCOMPARE(line(u": 3px"), (StyleLine{{}, u"3px"_s}));
        QVERIFY(isShownProperty(u"margin"_s));
        QVERIFY(!isShownProperty(u"margin-top"_s));
    }

    void smallest()
    {
        QCOMPARE(smallestNumber(u"font-size"), 0);
        QCOMPARE(smallestNumber(u"padding"), 0);
        QVERIFY(smallestNumber(u"margin") < -1000);
    }
};

QTEST_GUILESS_MAIN(TestStyleRows)
#include "tst_stylerows.moc"
