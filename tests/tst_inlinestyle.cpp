// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "inlinestyle.h"

#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestInlineStyle : public QObject
{
    Q_OBJECT

private slots:
    void setsOneProperty_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("property");
        QTest::addColumn<QString>("expected");

        const auto size = u"font-size"_s;
        QTest::newRow("empty") << u""_s << size << u"font-size: V;"_s;
        QTest::newRow("only spaces") << u" \n"_s << size << u"font-size: V;"_s;
        QTest::newRow("after another")
                << u"color: red;"_s << size << u"color: red; font-size: V;"_s;
        QTest::newRow("no semicolon") << u"color:red"_s << size << u"color:red; font-size: V;"_s;
        QTest::newRow("in place") << u"font-size:1em;color:red"_s << size
                                  << u"font-size:V;color:red"_s;
        QTest::newRow("spaces stay")
                << u" Font-Size :  1em  ; x"_s << size << u" Font-Size :  V  ; x"_s;
        QTest::newRow("last of two")
                << u"font-size: 1px; font-size: 2px"_s << size << u"font-size: 1px; font-size: V"_s;
        QTest::newRow("shorthand after") << u"font-size: 1px; font: 2px serif"_s << size
                                         << u"font-size: 1px; font: 2px serif; font-size: V;"_s;
        QTest::newRow("shorthand before") << u"font: 2px serif; font-size: 1px"_s << size
                                          << u"font: 2px serif; font-size: V"_s;
        QTest::newRow("one side after") << u"padding: 1px; padding-left: 2px"_s << u"padding"_s
                                        << u"padding: 1px; padding-left: 2px; padding: V;"_s;
        QTest::newRow("one corner after")
                << u"border-radius: 1px; border-top-left-radius: 2px;"_s << u"border-radius"_s
                << u"border-radius: 1px; border-top-left-radius: 2px; border-radius: V;"_s;
        QTest::newRow("background after")
                << u"background-color: red; background: blue"_s << u"background-color"_s
                << u"background-color: red; background: blue; background-color: V;"_s;
        QTest::newRow("all after") << u"color: red; all: unset"_s << u"color"_s
                                   << u"color: red; all: unset; color: V;"_s;
        QTest::newRow("similar name") << u"color: red; background-color: blue"_s << u"color"_s
                                      << u"color: V; background-color: blue"_s;
        QTest::newRow("max-width")
                << u"width: 1px; max-width: 2px"_s << u"width"_s << u"width: V; max-width: 2px"_s;
        QTest::newRow("important") << u"font-size: 1px ! IMPORTANT; color: red"_s << size
                                   << u"font-size: V !important; color: red"_s;
        QTest::newRow("important before")
                << u"font-size: 1px !important; font-size: 2px"_s << size
                << u"font-size: 1px !important; font-size: V !important"_s;
        QTest::newRow("important side")
                << u"padding-left: 2px !important"_s << u"padding"_s
                << u"padding-left: 2px !important; padding: V !important;"_s;
        QTest::newRow("comment after priority")
                << u"font-size: 10px !important /*keep*/; font: 20px serif"_s << size
                << u"font-size: 10px !important /*keep*/; font: 20px serif; font-size: V !important;"_s;
        QTest::newRow("comment between priority tokens")
                << u"font-size: 10px !/*keep*/important; font: 20px serif"_s << size
                << u"font-size: 10px !/*keep*/important; font: 20px serif; font-size: V !important;"_s;
        QTest::newRow("comments around value")
                << u"font-size: /*before*/ 10px /*after*/; color: red"_s << size
                << u"font-size: /*before*/ V /*after*/; color: red"_s;
        const QString comments = u"/**/"_s.repeated(32);
        QTest::newRow("adjacent comments before more value")
                << u"color: red"_s + comments + u" x"_s << u"color"_s << u"color: V"_s;
        QTest::newRow("adjacent comments after priority")
                << u"font-size: 10px !important"_s + comments + u"; font: 20px serif"_s
                << size << u"font-size: 10px !important"_s + comments
                        + u"; font: 20px serif; font-size: V !important;"_s;
        QTest::newRow("only adjacent comments")
                << comments << size << comments + u" font-size: V;"_s;
        QTest::newRow("priority text inside quotes")
                << u"font-size: 'x !important'; font: 20px serif"_s << size
                << u"font-size: 'x !important'; font: 20px serif; font-size: V;"_s;
        QTest::newRow("semicolon in address")
                << u"background: url(data:image/png;base64,AA); color: red"_s << u"color"_s
                << u"background: url(data:image/png;base64,AA); color: V"_s;
        QTest::newRow("semicolon in quotes") << u"--x: \"\\\";color: 1\"; color: red"_s
                                             << u"color"_s << u"--x: \"\\\";color: 1\"; color: V"_s;
        QTest::newRow("in a comment")
                << u"/* color: 1; */ color: red"_s << u"color"_s << u"/* color: 1; */ color: V"_s;
        QTest::newRow("comment at the end")
                << u"color: red; /* why */"_s << size << u"color: red; /* why */ font-size: V;"_s;
        QTest::newRow("open comment as value")
                << u"font-size: /*"_s << size << u"font-size: /**/V"_s;
        QTest::newRow("open comment at the end")
                << u"color: red; /* why"_s << size << u"color: red; /* why*/ font-size: V;"_s;
        QTest::newRow("comment in quotes is none")
                << u"--x: '/*'; color: red"_s << u"color"_s << u"--x: '/*'; color: V"_s;
        QTest::newRow("mistakes stay") << u";; nonsense; color red"_s << size
                                       << u";; nonsense; color red; font-size: V;"_s;
    }

    void setsOneProperty()
    {
        QFETCH(QString, text);
        QFETCH(QString, property);
        QFETCH(QString, expected);
        QCOMPARE(withStyle(text, property, u"V"_s), expected);
        // Setting again only replaces the value.
        QCOMPARE(withStyle(withStyle(text, property, u"W"_s), property, u"V"_s), expected);
    }

    void takesBackFromAChangedText_data()
    {
        QTest::addColumn<QString>("original");
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("expected");

        QTest::newRow("was not there")
                << u""_s << u"font-size: 70px; color: blue;"_s << u"color: blue;"_s;
        QTest::newRow("only ours") << u""_s << u"font-size: 70px;"_s << u""_s;
        QTest::newRow("had a value") << u"font-size: 1em"_s << u"font-size: 70px; color: blue;"_s
                                     << u"font-size: 1em; color: blue;"_s;
        QTest::newRow("page removed it")
                << u"font-size: 1em"_s << u"color: blue"_s << u"color: blue"_s;
        QTest::newRow("appended override of shorthand")
                << u"font-size: 10px; font: 20px serif"_s
                << u"font-size: 10px; font: 20px serif; font-size: 30px; color: blue;"_s
                << u"font-size: 10px; font: 20px serif; color: blue;"_s;
    }

    void takesBackFromAChangedText()
    {
        QFETCH(QString, original);
        QFETCH(QString, text);
        QFETCH(QString, expected);
        QCOMPARE(withStyleFrom(original, text, u"font-size"_s), expected);
    }

    void unfinishedTexts()
    {
        // Nothing sensible to expect, but they must not hurt.
        for (const char *text : {"color: 'red", "color: url(", "/* color", "color: red\\", ")))",
                                 "color: \"\\", "{;}", ":", "color:"}) {
            const QString broken = QString::fromLatin1(text);
            QVERIFY(!withStyle(broken, u"color"_s, u"V"_s).isEmpty());
            withStyleFrom(broken, broken, u"color"_s);
        }
    }
};

QTEST_GUILESS_MAIN(TestInlineStyle)
#include "tst_inlinestyle.moc"
