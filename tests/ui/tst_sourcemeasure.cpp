// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sourcemeasure.h"

#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestSourceMeasure : public QObject
{
    Q_OBJECT

private slots:
    void indents()
    {
        SourceMeasure measure;
        measure.setProperty("indent", 18.0);
        measure.setProperty("indentShare", 0.4);
        // With room, as wanted.
        QCOMPARE(measure.indentAt(0, 600), 0);
        QCOMPARE(measure.indentAt(3, 600), 54);
        QCOMPARE(measure.indentAt(6, 600), 108);
        // However deep it is and however slim, there is room for text, and never less indent
        // for what is further in.
        for (const double width : {131., 260., 524., 1000.}) {
            double before = 0;
            for (int level = 0; level < 200; ++level) {
                const double indent = measure.indentAt(level, width);
                QVERIFY(indent >= before);
                QVERIFY(indent <= width * 0.4);
                QCOMPARE(indent, std::round(indent));
                before = indent;
            }
        }
        // As deep as on YouTube, the steps can still be seen.
        QVERIFY(measure.indentAt(14, 524) > measure.indentAt(13, 524));
        QCOMPARE(measure.indentAt(5, 0), 0);
    }

    void remarks()
    {
        SourceMeasure measure;
        measure.setProperty("remarkLine", 20.0);
        measure.setProperty("remarkPadding", 10.0);
        QCOMPARE(measure.remarkHeight({}, true, 0, 400), 0);
        QCOMPARE(measure.remarkHeight(u"One line."_s, false, 0, 4000), 40);
        QCOMPARE(measure.remarkHeight(u"One line."_s, true, 0, 4000), 60);
        QVERIFY(measure.remarkHeight(u"Some more words than fit."_s, false, 0, 90) > 40);
    }
};

QTEST_MAIN(TestSourceMeasure)

#include "tst_sourcemeasure.moc"
