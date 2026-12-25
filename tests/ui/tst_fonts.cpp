// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QFile>
#include <QFontDatabase>
#include <QFontInfo>
#include <QTest>

// The bundled fonts have the weights that Theme.qml asks for.
class TestFonts : public QObject
{
    Q_OBJECT

private slots:
    void weights_data();
    void weights();
};

void TestFonts::weights_data()
{
    QTest::addColumn<QString>("file");
    QTest::addColumn<QString>("family");
    QTest::addColumn<QList<int>>("weights");

    QTest::newRow("sans") << "WakabaSans" << "Wakaba Sans"
                          << QList<int>{400, 500, 550, 600, 650, 700, 750, 800};
    QTest::newRow("serif") << "WakabaSerif" << "Wakaba Serif" << QList<int>{730};
    QTest::newRow("mono") << "WakabaMono" << "Wakaba Mono" << QList<int>{520, 600, 700};
}

void TestFonts::weights()
{
    QFETCH(const QString, file);
    QFETCH(const QString, family);
    QFETCH(const QList<int>, weights);

    const QString path = QStringLiteral(":/qt/qml/Wakaba/Ui/fonts/%1.ttf").arg(file);
    QVERIFY(QFile::exists(path));
    const int id = QFontDatabase::addApplicationFont(path);
    QCOMPARE(QFontDatabase::applicationFontFamilies(id), QStringList{family});
    for (const int weight : weights) {
        QFont font(family);
        font.setWeight(QFont::Weight(weight));
        const QFontInfo info(font);
        QCOMPARE(info.family(), family);
        QCOMPARE(info.weight(), weight);
    }
}

QTEST_MAIN(TestFonts)
#include "tst_fonts.moc"
