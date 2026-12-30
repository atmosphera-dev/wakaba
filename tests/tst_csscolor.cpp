// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "csscolor.h"

#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestCssColor : public QObject
{
    Q_OBJECT

private slots:
    void dark()
    {
        QVERIFY(isDark({17, 38, 72}));
        QVERIFY(isDark({0, 0, 0}));
        QVERIFY(!isDark({255, 252, 245}));
        QVERIFY(!isDark({160, 160, 160}));
    }

    void computed_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("css");
        QTest::addColumn<QString>("qt");

        const auto same = [](const char *text, const QString &hex) {
            QTest::newRow(text) << QString::fromLatin1(text) << hex << hex;
        };
        same("rgb(38, 54, 83)", u"#263653"_s);
        same("rgba(1, 2, 3, 1)", u"#010203"_s);
        QTest::newRow("clear") << u"rgba(0, 0, 0, 0)"_s << u"#00000000"_s << u"#00000000"_s;
        QTest::newRow("half") << u"rgba(255, 128, 0, 0.5)"_s << u"#FF800080"_s << u"#80FF8000"_s;
        same("color(srgb 0.2 0.4 0.6)", u"#336699"_s);
        QTest::newRow("srgb alpha")
                << u"color(srgb 1 0 0 / 0.2)"_s << u"#FF000033"_s << u"#33FF0000"_s;
        // Expected values are what Chromium 156 paints.
        same("oklab(1 0 0)", u"#FFFFFF"_s);
        same("oklch(0.7 0.15 200)", u"#00B9C3"_s);
        same("oklch(0.5 0.2 none)", u"#B4065F"_s);
        QTest::newRow("oklab alpha")
                << u"oklab(0.6 0.1 -0.1 / 0.5)"_s << u"#9F63BA80"_s << u"#809F63BA"_s;
    }

    void computed()
    {
        QFETCH(QString, text);
        QFETCH(QString, css);
        QFETCH(QString, qt);
        const auto color = parseComputedColor(text);
        QVERIFY(color);
        QCOMPARE(cssHex(*color), css);
        QCOMPARE(qtHex(*color), qt);
        QCOMPARE(parseQtHex(qt), color);
    }

    void notColors_data()
    {
        QTest::addColumn<QString>("text");
        for (const char *text :
             {"", "48px", "none", "rgb(1, 2)", "rgb(1, 2, 3, 4, 5)", "rgb(a, b, c)",
              "color(display-p3 1 0 0)", "lab(50 20 30)", "srgb 1 2 3", "rgb(srgb 1 2 3)"}) {
            QTest::newRow(text) << QString::fromLatin1(text);
        }
    }

    void notColors()
    {
        QFETCH(QString, text);
        QVERIFY(!parseComputedColor(text));
    }

    void hexTexts()
    {
        QCOMPARE(parseCssHex(u"#1a2B3c"), (CssColor{0x1a, 0x2b, 0x3c}));
        QCOMPARE(parseCssHex(u"#1a2b3c80"), (CssColor{0x1a, 0x2b, 0x3c, 0x80}));
        QCOMPARE(parseCssHex(u"#f0a"), (CssColor{0xff, 0, 0xaa}));
        QCOMPARE(parseCssHex(u"#f0a8"), (CssColor{0xff, 0, 0xaa, 0x88}));
        for (const auto *text : {u"", u"#", u"#12", u"#12345", u"#1234567", u"123456", u"#ggg"})
            QCOMPARE(parseCssHex(text), std::nullopt);
    }

    void qtTexts()
    {
        QCOMPARE(parseQtHex(u"#ff8000"), (CssColor{255, 128, 0, 255}));
        QCOMPARE(parseQtHex(u"#80ff8000"), (CssColor{255, 128, 0, 128}));
        for (const char *text : {"", "ff8000", "#ff800", "#ff80001", "red", "#ff8000 "})
            QVERIFY2(!parseQtHex(QString::fromLatin1(text)), text);
    }
};

QTEST_GUILESS_MAIN(TestCssColor)
#include "tst_csscolor.moc"
