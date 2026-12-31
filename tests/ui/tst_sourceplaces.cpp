// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sourceplaces.h"

#include <QFont>
#include <QTest>
#include <QTextLayout>

#include <cmath>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestSourcePlaces : public QObject
{
    Q_OBJECT

private:
    static QVariantMap span(const QString &kind, const QString &text, int node = 0)
    {
        QVariantMap span{{u"kind"_s, kind}, {u"text"_s, text}};
        if (node != 0)
            span.insert(u"node"_s, node);
        return span;
    }
    // <h1>Hot lava</h1>, in letters of one width.
    static void setHeading(SourcePlaces &places, double width)
    {
        places.setProperty("spans",
                           QVariantList{span(u"tag"_s, u"<h1>"_s),
                                        span(u"text"_s, u"Hot lava"_s, 7),
                                        span(u"tag"_s, u"</h1>"_s)});
        QFont font(u"DejaVu Sans Mono"_s);
        font.setPixelSize(20);
        places.setProperty("font", font);
        places.setProperty("width", width);
        places.setProperty("lineHeight", 30);
    }

private slots:
    void oneLine()
    {
        SourcePlaces places;
        setHeading(places, 1000);
        const QList<QRectF> boxes = places.boxes(1);
        QCOMPARE(boxes.size(), 1);
        const double letter = boxes.first().width() / 8;
        QCOMPARE(boxes.first(), QRectF(4 * letter, 0, 8 * letter, 30));
        QCOMPARE(places.boxesOf(1, 4, 6), QList{QRectF(8 * letter, 0, 2 * letter, 30)});
        QCOMPARE(places.cursor(1, 8), QPointF(12 * letter, 0));

        QCOMPARE(places.letterAt(1, {6.1 * letter, 10}), 2);
        QCOMPARE(places.letterAt(1, {0, 10}), 0);
        QCOMPARE(places.letterAt(1, {500, 10}), 8);
        QCOMPARE(places.pieceAt({6 * letter, 10}), 1);
        QCOMPARE(places.pieceAt({2 * letter, 10}), -1);
        QCOMPARE(places.pieceAt({6 * letter, 40}), -1);
    }

    void severalLines()
    {
        SourcePlaces places;
        setHeading(places, 1000);
        const double letter = places.boxes(1).first().width() / 8;
        const int version = places.version();
        // Room for "<h1>Hot " and not for what follows.
        setHeading(places, 9 * letter);
        QVERIFY(places.version() > version);
        const QList<QRectF> boxes = places.boxes(1);
        QCOMPARE(boxes.size(), 2);
        QCOMPARE(boxes.last(), QRectF(0, 30, 4 * letter, 30));
        QCOMPARE(places.cursor(1, 4), QPointF(0, 30));
        QCOMPARE(places.letterAt(1, {letter, 40}), 5);
        QCOMPARE(places.pieceAt({letter, 40}), 1);
    }

    // Arabic runs from right to left, also in a line that runs the other way.
    void rightToLeft_data()
    {
        QTest::addColumn<QStringList>("texts");
        QTest::newRow("alone") << QStringList{u"البركان"_s};
        QTest::newRow("in a tag") << QStringList{u"<p>"_s, u"البركان هو المكان"_s, u"</p>"_s};
        QTest::newRow("with a number") << QStringList{u"<p>"_s, u"الحمم 123 من الأرض"_s, u"</p>"_s};
        QTest::newRow("both ways") << QStringList{u"<p>"_s, u"Hot البركان lava"_s, u"</p>"_s};
        QTest::newRow("beside each other") << QStringList{u"البركان"_s, u" هو "_s, u"المكان"_s};
    }

    void rightToLeft()
    {
        QFETCH(QStringList, texts);
        for (const double width : {1000.0, 90.0}) {
            SourcePlaces places;
            setHeading(places, width);
            QVariantList spans;
            for (int i = 0; i < texts.size(); ++i)
                spans << span(u"text"_s, texts.at(i), i + 1);
            places.setProperty("spans", spans);
            QList<QRectF> all;
            // Every letter has its place, also the first and the last one of a direction.
            QTextLayout line(texts.join(QString()));
            QFont font(u"DejaVu Sans Mono"_s);
            font.setPixelSize(20);
            line.setFont(font);
            line.beginLayout();
            QTextLine whole = line.createLine();
            whole.setLineWidth(10000);
            line.endLayout();
            double covered = 0;
            for (int i = 0; i < texts.size(); ++i) {
                const auto boxes = places.boxes(i);
                QVERIFY(!boxes.isEmpty());
                for (const QRectF &box : boxes) {
                    QVERIFY2(box.width() >= 0, qPrintable(QString::number(box.width())));
                    covered += box.width();
                    if (box.width() < 1)
                        continue;
                    // The kid picks what is under the pointer.
                    for (const double part : {0.1, 0.5, 0.9})
                        QCOMPARE(places.pieceAt({box.left() + part * box.width(), box.center().y()}),
                                 i);
                    // No letter is in two of them.
                    for (const QRectF &other : std::as_const(all)) {
                        const QRectF both = box.intersected(other);
                        QVERIFY2(both.width() < 1.5 || both.height() < 1,
                                 qPrintable(QString::number(both.width())));
                    }
                    all << box;
                }
            }
            if (width == 1000)
                QVERIFY2(std::abs(covered - whole.naturalTextWidth()) < 1,
                         qPrintable(u"%1 of %2"_s.arg(covered).arg(whole.naturalTextWidth())));
        }
    }

    void words()
    {
        SourcePlaces places;
        setHeading(places, 1000);
        QCOMPARE(places.wordAt(1, 0), QPoint(0, 3));
        QCOMPARE(places.wordAt(1, 2), QPoint(0, 3));
        QCOMPARE(places.wordAt(1, 5), QPoint(4, 8));
        QCOMPARE(places.wordAt(1, 8), QPoint(4, 8));
    }

    // As between the quotes of alt="". Nobody could click on nothing.
    void emptyPiece()
    {
        SourcePlaces places;
        setHeading(places, 1000);
        const double letter = places.boxes(1).first().width() / 8;
        places.setProperty("spans",
                           QVariantList{span(u"attribute"_s, u"alt=\""_s),
                                        span(u"attribute"_s, QString(), 7),
                                        span(u"attribute"_s, u"\""_s)});
        QCOMPARE(places.boxes(1), QList{QRectF(5 * letter, 0, 0, 30)});
        QCOMPARE(places.pieceAt({5 * letter + 4, 10}), 1);
        QCOMPARE(places.pieceAt({5 * letter - 8, 10}), -1);
    }
};

QTEST_MAIN(TestSourcePlaces)

#include "tst_sourceplaces.moc"
