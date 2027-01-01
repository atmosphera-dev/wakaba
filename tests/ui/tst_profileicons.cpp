// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profileicons.h"
#include "roundedpicture.h"

#include <QAbstractItemModelTester>
#include <QQmlFile>
#include <QTest>
#include <cmath>

using namespace wakaba;
using namespace Qt::StringLiterals;

static double whiteContrast(QColor color)
{
    const auto linear = [](double c) {
        return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
    };
    const double y = 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF())
            + 0.0722 * linear(color.blueF());
    return 1.05 / (y + 0.05);
}

class TestProfileIcons : public QObject
{
    Q_OBJECT

private slots:
    void placeDefaults()
    {
        const ProfileIcons icons;
        for (const auto &id : {u"no-profile"_s, u"guest"_s}) {
            for (int side : {26, 40, 128}) {
                const auto source = icons.picture(id, side);
                const auto image = loadPicture(source, {side, side});
                QCOMPARE(image.size(), QSize(side, side));
                QVERIFY(image.pixelColor(side / 2, side / 3).alpha() > 0);
                QCOMPARE(icons.chrome({}, source), icons.chrome(id, {}));
                QCOMPARE(loadPicture(icons.embedded(source, side), {side, side}).size(), image.size());
            }
            QVERIFY(whiteContrast(icons.deep(id)) >= 4.5);
            QVERIFY(whiteContrast(icons.deep(id)) / whiteContrast(icons.base(id)) >= 3);
            QVERIFY(whiteContrast(QColor(0x152f2b)) / whiteContrast(icons.base(id)) >= 4.5);
        }
        QVERIFY(icons.picture(u"guest"_s, 40) != icons.picture(u"no-profile"_s, 40));
    }

    void windowColors()
    {
        const ProfileIcons icons;
        const auto ids = icons.colorIds();
        QCOMPARE(ids.size(), 8);
        const auto picture = icons.picture(u"bunny"_s, 42);
        QCOMPARE(icons.chrome({}, picture, u"unknown"_s), icons.chrome({}, picture));
        QSet<QRgb> bases;
        for (const auto &id : ids) {
            const auto colors = icons.chrome({}, picture, id);
            QCOMPARE(colors, icons.chrome(u"guest"_s, {}, id));
            const auto base = colors.value(u"base"_s).value<QColor>();
            const auto deep = colors.value(u"deep"_s).value<QColor>();
            QVERIFY(base.isValid() && deep.isValid());
            QVERIFY(whiteContrast(deep) >= 4.5);
            QVERIFY(whiteContrast(QColor(0x152f2b)) / whiteContrast(base) >= 4.5);
            QVERIFY(whiteContrast(deep) / whiteContrast(base) >= 4.5);
            QVERIFY(whiteContrast(QColor(0x215bdf)) / whiteContrast(base) >= 3);
            bases.insert(base.rgb());
        }
        QCOMPARE(bases.size(), ids.size());
    }

    void useEveryIconBeforeRepeating()
    {
        ProfileIcons icons;
        QSet<QString> used;
        for (int i = 0; i < icons.rowCount(); ++i) {
            const auto next = icons.nextIcon(used);
            QVERIFY(!icons.picture(next, 42).isEmpty());
            QVERIFY(!used.contains(next));
            used.insert(next);
        }
        QVERIFY(used.contains(icons.nextIcon(used)));
        used.remove(u"rocket"_s);
        QCOMPARE(icons.nextIcon(used), u"rocket"_s);
    }

    void embedded()
    {
        const ProfileIcons icons;
        const QUrl picture = icons.embedded(icons.picture(u"rocket"_s, 128), 84);
        QVERIFY(picture.toString().startsWith(u"data:image/png;base64,"_s));
        QCOMPARE(loadPicture(picture, {84, 84}),
                 loadPicture(icons.picture(u"rocket"_s, 128), {84, 84}));
        QCOMPARE(icons.embedded(QUrl(u"file:///no/such/picture.png"_s), 84), QUrl());
    }

    void ownPicture()
    {
        QImage image(8, 8, QImage::Format_ARGB32);
        for (QColor color : {QColor(255, 254, 245), QColor(1, 12, 25), QColor(184, 184, 184),
                             QColor(255, 255, 255)}) {
            image.fill(color);
            const auto pair = pictureColors(image);
            const auto deep = pair.value(u"deep"_s).value<QColor>();
            const auto base = pair.value(u"base"_s).value<QColor>();
            QVERIFY(deep.isValid() && base.isValid());
            QVERIFY(whiteContrast(deep) >= 4.5);
            QVERIFY(whiteContrast(deep) / whiteContrast(base) >= 3);
            QVERIFY(base.lightness() > 210);
            if (color.value() < 118)
                QCOMPARE(deep, color);
            if (color.red() == color.blue())
                QCOMPARE(deep.red(), deep.blue());
        }
        image.fill(Qt::transparent);
        QVERIFY(pictureColors(image).isEmpty());
    }

    void chosenPicture()
    {
        ProfileIcons icons;
        const auto id = u"bunny"_s;
        for (int size : {42, 84, 168}) {
            const auto colors = icons.chrome(u"open-book"_s, icons.picture(id, size));
            QCOMPARE(colors.value(u"base"_s).value<QColor>(), icons.base(id));
            QCOMPARE(colors.value(u"deep"_s).value<QColor>(), icons.deep(id));
        }
        QCOMPARE(icons.chrome(id, {}).value(u"deep"_s).value<QColor>(), icons.deep(id));
    }

    void catalogue()
    {
        ProfileIcons icons;
        QAbstractItemModelTester tester(&icons,
                                        QAbstractItemModelTester::FailureReportingMode::QtTest);
        QCOMPARE(icons.rowCount(), 50);
        QCOMPARE(icons.index(0).data(ProfileIcons::Id).toString(), u"home"_s);
        QSet<QString> ids;
        for (int row = 0; row < icons.rowCount(); ++row) {
            const auto index = icons.index(row);
            const auto id = index.data(ProfileIcons::Id).toString();
            QVERIFY(!id.isEmpty() && !ids.contains(id));
            ids.insert(id);
            QVERIFY(!index.data(ProfileIcons::Label).toString().isEmpty());
            QVERIFY(!index.data(ProfileIcons::Category).toString().isEmpty());
            QCOMPARE(index.data(ProfileIcons::Base).value<QColor>(), icons.base(id));
            QCOMPARE(index.data(ProfileIcons::Deep).value<QColor>(), icons.deep(id));
            QVERIFY(icons.base(id).isValid() && icons.deep(id).isValid());
            QVERIFY2(whiteContrast(icons.deep(id)) >= 4.5, qPrintable(id));
            QVERIFY2(whiteContrast(icons.deep(id)) / whiteContrast(icons.base(id)) >= 3,
                     qPrintable(id));
            for (int size : {64, 128, 256}) {
                const auto url = icons.picture(id, size);
                QCOMPARE(url.scheme(), u"qrc"_s);
                QVERIFY(url.path().endsWith(u"/"_s + id + u".png"_s));
                const QImage image(QQmlFile::urlToLocalFileOrQrc(url));
                QCOMPARE(image.size(), QSize(size, size));
            }
        }
        QVERIFY(icons.picture(u"unknown"_s, 42).isEmpty());
    }
};

QTEST_MAIN(TestProfileIcons)
#include "tst_profileicons.moc"
