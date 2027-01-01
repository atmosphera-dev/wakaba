// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "roundedpicture.h"

#include <QBuffer>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <QTest>

using namespace wakaba;

class TestRoundedPicture : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void loads();
    void loadsWithoutAFile();
    void refusesOtherPlaces();
    void roundsCorners();
    void lockedPicture();
    void paintsNothingWithoutAPicture();

private:
    static QImage painted(const QUrl &source, bool grayscale = false);

    QTemporaryDir m_folder;
    QUrl m_red;
};

void TestRoundedPicture::initTestCase()
{
    QVERIFY(m_folder.isValid());
    QImage red(10, 10, QImage::Format_RGB32);
    red.fill(Qt::red);
    const QString path = m_folder.filePath(QStringLiteral("red.png"));
    QVERIFY(red.save(path));
    m_red = QUrl::fromLocalFile(path);
}

QImage TestRoundedPicture::painted(const QUrl &source, bool grayscale)
{
    RoundedPicture picture;
    picture.setSize({40, 40});
    picture.setSource(source);
    picture.setRadius(12);
    picture.setGrayscale(grayscale);
    QImage image(40, 40, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    picture.paint(&painter);
    return image;
}

void TestRoundedPicture::loads()
{
    const QImage image = loadPicture(m_red, {20, 30});
    QCOMPARE(image.size(), QSize(20, 30));
    QCOMPARE(image.pixelColor(10, 10), QColor(Qt::red));
}

// A picture that was just chosen is in no file of ours yet.
void TestRoundedPicture::loadsWithoutAFile()
{
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    QVERIFY(loadPicture(m_red, {8, 8}).save(&buffer, "PNG"));
    const QImage image = loadPicture(pictureAddress(png), {20, 30});
    QCOMPARE(image.size(), QSize(20, 30));
    QCOMPARE(image.pixelColor(10, 10), QColor(Qt::red));
    QVERIFY(loadPicture(pictureAddress("no picture"), {20, 20}).isNull());
    QVERIFY(loadPicture(QUrl(QStringLiteral("data:text/plain,hello")), {20, 20}).isNull());
}

void TestRoundedPicture::refusesOtherPlaces()
{
    QVERIFY(loadPicture(QUrl(QStringLiteral("https://example.org/a.png")), {20, 20}).isNull());
    QVERIFY(loadPicture(QUrl::fromLocalFile(m_folder.filePath(QStringLiteral("none.png"))),
                        {20, 20})
                    .isNull());
    QVERIFY(loadPicture(m_red, {}).isNull());
}

void TestRoundedPicture::roundsCorners()
{
    const QImage image = painted(m_red);
    for (const QPoint corner : {QPoint(0, 0), QPoint(39, 0), QPoint(0, 39), QPoint(39, 39)})
        QCOMPARE(image.pixelColor(corner).alpha(), 0);
    for (const QPoint inside : {QPoint(20, 20), QPoint(20, 0), QPoint(0, 20), QPoint(39, 20)})
        QCOMPARE(image.pixelColor(inside), QColor(Qt::red));
}

void TestRoundedPicture::lockedPicture()
{
    QImage input(40, 40, QImage::Format_ARGB32);
    input.fill(QColor(240, 60, 20, 128));
    input.setPixelColor(10, 20, Qt::black);
    input.setPixelColor(30, 20, Qt::white);
    QByteArray png;
    QBuffer buffer(&png);
    QVERIFY(buffer.open(QIODevice::WriteOnly));
    QVERIFY(input.save(&buffer, "PNG"));
    const auto source = pictureAddress(png);
    const auto gray = painted(source, true);
    const auto center = gray.pixelColor(20, 20);
    const auto dark = gray.pixelColor(10, 20);
    const auto light = gray.pixelColor(30, 20);
    QVERIFY(gray.isGrayscale());
    QVERIFY(dark.red() >= 40 && light.red() <= 215);
    QVERIFY(light.red() - dark.red() > 120);
    QVERIFY(dark.alpha() > 170 && dark.alpha() < 220);
    QCOMPARE(light.alpha(), dark.alpha());
    QVERIFY(qAbs(2 * center.alpha() - dark.alpha()) <= 2);
    QCOMPARE(center.red(), center.green());
    QCOMPARE(center.green(), center.blue());
    QVERIFY(center.red() > dark.red() && center.red() < light.red());
    QCOMPARE(gray.pixelColor(0, 0).alpha(), 0);
    QVERIFY(!painted(source).isGrayscale());
    QVERIFY(painted(m_red, true).isGrayscale());
}

void TestRoundedPicture::paintsNothingWithoutAPicture()
{
    QCOMPARE(painted({}).pixelColor(20, 20).alpha(), 0);
}

QTEST_MAIN(TestRoundedPicture)
#include "tst_roundedpicture.moc"
