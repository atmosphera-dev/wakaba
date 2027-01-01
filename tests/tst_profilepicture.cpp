// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profilepicture.h"
#include "testfiles.h"
#include "testpictures.h"

#include <QColorSpace>
#include <QDir>
#include <QImageReader>
#include <QImageWriter>
#include <QTemporaryDir>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestProfilePicture : public QObject
{
    Q_OBJECT

private:
    const QList<QColor> m_upright{Qt::red, Qt::green, Qt::blue, Qt::yellow};
    QTemporaryDir m_dir;
    QString m_path;

    static QImage imageOf(const ProfilePicture &picture)
    {
        return QImage::fromData(picture.png(), "PNG");
    }

    static bool areClose(const QList<QColor> &a, const QList<QColor> &b)
    {
        const auto close = [](int x, int y) { return qAbs(x - y) <= 12; };
        for (int i = 0; i < a.size(); ++i) {
            if (!close(a.at(i).red(), b.at(i).red()) || !close(a.at(i).green(), b.at(i).green())
                || !close(a.at(i).blue(), b.at(i).blue())) {
                qWarning() << a << b;
                return false;
            }
        }
        return true;
    }

    // The kinds of the parts a PNG file is made of.
    static QList<QByteArray> partsOf(const QByteArray &png)
    {
        QList<QByteArray> parts;
        for (qsizetype at = 8; at + 8 <= png.size();) {
            parts.append(png.sliced(at + 4, 4));
            at += 12 + qFromBigEndian<quint32>(png.constData() + at);
        }
        return parts;
    }

    PictureProblem problemWith(const QString &path) const
    {
        PictureProblem problem = PictureProblem::None;
        const bool isRead = ProfilePicture::fromFile(path, &problem).has_value();
        if (isRead != (problem == PictureProblem::None))
            qFatal("the picture and the problem contradict each other");
        return problem;
    }

private slots:
    void initTestCase() { QVERIFY(m_dir.isValid()); }

    void init()
    {
        m_path = m_dir.filePath(u"picture"_s);
        QFile::remove(m_path);
    }

    void cutsTheMiddle_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("square") << QSize(256, 256);
        QTest::newRow("wide") << QSize(1000, 400);
        QTest::newRow("high") << QSize(300, 900);
        QTest::newRow("odd") << QSize(701, 333);
        QTest::newRow("small") << QSize(20, 16);
        QTest::newRow("very wide") << QSize(4000, 40);
    }

    void cutsTheMiddle()
    {
        QFETCH(QSize, size);
        QVERIFY(writeFile(m_path, encoded(quarters(size), "PNG")));
        PictureProblem problem = PictureProblem::Unreadable;
        const auto picture = ProfilePicture::fromFile(m_path, &problem);
        QVERIFY(picture);
        QCOMPARE(problem, PictureProblem::None);
        const QImage image = imageOf(*picture);
        QCOMPARE(image.size(), QSize(256, 256));
        QVERIFY(areClose(quarterColors(image), m_upright));
        // Nothing of the black sides.
        QVERIFY(areClose({image.pixelColor(2, 128 - 40), image.pixelColor(253, 128 - 40)},
                         {Qt::red, Qt::green}));
    }

    void smallestPicture()
    {
        QImage image(1, 1, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(writeFile(m_path, encoded(image, "PNG")));
        const auto picture = ProfilePicture::fromFile(m_path);
        QVERIFY(picture);
        QCOMPARE(imageOf(*picture).size(), QSize(256, 256));
        QCOMPARE(imageOf(*picture).pixelColor(128, 128), QColor(Qt::red));
    }

    void keepsTransparency()
    {
        QImage image(64, 64, QImage::Format_ARGB32);
        image.fill(Qt::transparent);
        QVERIFY(writeFile(m_path, encoded(image, "PNG")));
        const auto picture = ProfilePicture::fromFile(m_path);
        QVERIFY(picture);
        QCOMPARE(imageOf(*picture).pixelColor(128, 128).alpha(), 0);
    }

    // Every format this Qt can write is also one a kid can bring.
    void formats_data()
    {
        QTest::addColumn<QByteArray>("format");
        for (const QByteArray &format : QImageWriter::supportedImageFormats()) {
            if (QImageReader::supportedImageFormats().contains(format))
                QTest::newRow(format) << format;
        }
    }

    void formats()
    {
        QFETCH(QByteArray, format);
        // Icons can't be larger, and Qt makes a square of every icns.
        const QSize size = format == "icns"          ? QSize(128, 128)
                : format == "ico" || format == "cur" ? QSize(200, 100)
                                                     : QSize(600, 300);
        QVERIFY(writeFile(m_path, encoded(quarters(size), format)));
        const auto picture = ProfilePicture::fromFile(m_path);
        QVERIFY(picture);
        // These have no colors.
        if (!QByteArrayList({"pbm", "pgm", "wbmp", "xbm"}).contains(format))
            QVERIFY(areClose(quarterColors(imageOf(*picture)), m_upright));
    }

    void turnedByMetadata_data()
    {
        QTest::addColumn<int>("orientation");
        QTest::addColumn<QList<QColor>>("colors");
        const QColor r = Qt::red, g = Qt::green, b = Qt::blue, y = Qt::yellow;
        QTest::newRow("upright") << 1 << QList<QColor>{r, g, b, y};
        QTest::newRow("mirrored") << 2 << QList<QColor>{g, r, y, b};
        QTest::newRow("upside down") << 3 << QList<QColor>{y, b, g, r};
        QTest::newRow("flipped") << 4 << QList<QColor>{b, y, r, g};
        QTest::newRow("transposed") << 5 << QList<QColor>{r, b, g, y};
        QTest::newRow("quarter to the right") << 6 << QList<QColor>{b, r, y, g};
        QTest::newRow("transversed") << 7 << QList<QColor>{y, g, b, r};
        QTest::newRow("quarter to the left") << 8 << QList<QColor>{g, y, r, b};
    }

    void turnedByMetadata()
    {
        QFETCH(int, orientation);
        QFETCH(QList<QColor>, colors);
        const QByteArray jpeg = encoded(quarters({800, 400}), "JPG");
        QVERIFY(writeFile(m_path, withExif(jpeg, quint16(orientation), "Camera")));
        const auto picture = ProfilePicture::fromFile(m_path);
        QVERIFY(picture);
        QVERIFY(areClose(quarterColors(imageOf(*picture)), colors));
    }

    void nothingElseOfTheOriginal()
    {
        QImage original = quarters({400, 300});
        original.setText(u"Description"_s, u"SecretPlace"_s);
        original.setDotsPerMeterX(1234);
        original.setColorSpace(QColorSpace(QColorSpace::AdobeRgb));
        const QString png = m_dir.filePath(u"SecretName.png"_s);
        QVERIFY(writeFile(png, encoded(original, "PNG")));
        QVERIFY(readFile(png).contains("SecretPlace"));
        const QString jpeg = m_dir.filePath(u"SecretName.jpg"_s);
        QVERIFY(writeFile(jpeg, withExif(encoded(original, "JPG"), 1, "SecretCamera")));
        QVERIFY(readFile(jpeg).contains("SecretCamera"));

        for (const QString &path : {png, jpeg}) {
            const auto picture = ProfilePicture::fromFile(path);
            QVERIFY(picture);
            QVERIFY(!picture->png().contains("Secret"));
            const QList<QByteArray> parts = partsOf(picture->png());
            QCOMPARE(parts.first(), QByteArray("IHDR"));
            QCOMPARE(parts.last(), QByteArray("IEND"));
            for (const QByteArray &part : parts)
                QVERIFY2(QByteArrayList({"IHDR", "pHYs", "IDAT", "IEND"}).contains(part), part);
            QCOMPARE(imageOf(*picture).dotsPerMeterX(), 3780);
            QVERIFY(imageOf(*picture).textKeys().isEmpty());
        }
    }

    // The colors are converted, not only their name dropped.
    void otherColorSpaces()
    {
        QImage image(64, 64, QImage::Format_RGB32);
        image.fill(QColor(100, 200, 100));
        const QColor expected = [&] {
            QImage converted = image;
            converted.setColorSpace(QColorSpace(QColorSpace::AdobeRgb));
            converted.convertToColorSpace(QColorSpace(QColorSpace::SRgb));
            return converted.pixelColor(32, 32);
        }();
        QVERIFY(expected != QColor(100, 200, 100));
        image.setColorSpace(QColorSpace(QColorSpace::AdobeRgb));
        QVERIFY(writeFile(m_path, encoded(image, "PNG")));
        const auto picture = ProfilePicture::fromFile(m_path);
        QVERIFY(picture);
        QVERIFY(areClose({imageOf(*picture).pixelColor(128, 128)}, {expected}));
    }

    void firstFrameOfAMovingPicture()
    {
        // Two frames of 1 x 1, the first red and the second blue.
        const QByteArray gif =
                QByteArray::fromHex("474946383961010001008000 00ff00000000ff"
                                    "21ff0b4e45545343415045322e300301000000"
                                    "21f904000a000000 2c00000000010001000002024401 00"
                                    "21f904000a000000 2c0000000001000100000202 4c01 00"
                                    "3b");
        QVERIFY(writeFile(m_path, gif));
        QImageReader reader(m_path);
        QCOMPARE(reader.format(), QByteArray("gif"));
        QVERIFY(reader.supportsAnimation());
        const auto picture = ProfilePicture::fromFile(m_path);
        QVERIFY(picture);
        QCOMPARE(imageOf(*picture).pixelColor(128, 128), QColor(Qt::red));
    }

    void tooManyPixels_data()
    {
        QTest::addColumn<quint32>("width");
        QTest::addColumn<quint32>("height");
        QTest::addColumn<PictureProblem>("problem");
        // Only these headers exist, so what is not refused for its size can't be read.
        QTest::newRow("as many as allowed") << 8000u << 8000u << PictureProblem::Unreadable;
        QTest::newRow("one row more") << 8000u << 8001u << PictureProblem::TooLarge;
        QTest::newRow("huge") << 100'000u << 100'000u << PictureProblem::TooLarge;
        QTest::newRow("long line") << 1'000'000u << 65u << PictureProblem::TooLarge;
    }

    void tooManyPixels()
    {
        QFETCH(quint32, width);
        QFETCH(quint32, height);
        QFETCH(PictureProblem, problem);
        QVERIFY(writeFile(m_path, pngHeader(width, height)));
        QCOMPARE(problemWith(m_path), problem);
    }

    void largestPicture()
    {
        QVERIFY(writeFile(m_path, encoded(quarters({8000, 8000}), "PNG")));
        const auto picture = ProfilePicture::fromFile(m_path);
        QVERIFY(picture);
        QVERIFY(areClose(quarterColors(imageOf(*picture)), m_upright));
    }

    void largeFiles()
    {
        // Readers don't mind what comes after the picture.
        QFile file(m_path);
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.write(encoded(quarters({64, 64}), "PNG")) > 0);
        QVERIFY(file.resize(ProfilePicture::largestFile));
        QCOMPARE(problemWith(m_path), PictureProblem::None);
        QVERIFY(file.resize(ProfilePicture::largestFile + 1));
        QCOMPARE(problemWith(m_path), PictureProblem::TooLarge);
    }

    void unreadable_data()
    {
        QTest::addColumn<QByteArray>("bytes");
        const QByteArray png = encoded(quarters({64, 64}), "PNG");
        const QByteArray jpeg = encoded(quarters({64, 64}), "JPG");
        QTest::newRow("empty") << QByteArray();
        QTest::newRow("text") << QByteArray("hello");
        QTest::newRow("page") << QByteArray("<!doctype html><title>Hi</title>");
        QTest::newRow("cut png") << png.first(png.size() / 2);
        QTest::newRow("start of a png") << png.first(8);
        QTest::newRow("start of a jpeg") << jpeg.first(20);
        QTest::newRow("no pixels") << pngHeader(0, 0);
    }

    void unreadable()
    {
        QFETCH(QByteArray, bytes);
        QVERIFY(writeFile(m_path, bytes));
        QCOMPARE(problemWith(m_path), PictureProblem::Unreadable);
    }

    void notAFile()
    {
        QCOMPARE(problemWith(m_dir.filePath(u"missing"_s)), PictureProblem::Unreadable);
        QCOMPARE(problemWith(m_dir.path()), PictureProblem::Unreadable);
        QCOMPARE(problemWith(u"/dev/zero"_s), PictureProblem::Unreadable);
        QCOMPARE(problemWith(QString()), PictureProblem::Unreadable);
    }
};

QTEST_GUILESS_MAIN(TestProfilePicture)
#include "tst_profilepicture.moc"
