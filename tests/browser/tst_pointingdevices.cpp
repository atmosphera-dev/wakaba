// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pointingdevices.h"

#include <QTest>

using namespace wakaba;

class TestPointingDevices : public QObject
{
    Q_OBJECT

private slots:
    void settings_data()
    {
        QTest::addColumn<bool>("mouse");
        QTest::addColumn<bool>("touch");
        QTest::addColumn<QByteArray>("setting");

        QTest::newRow("mouse") << true << false
                               << QByteArray("primaryPointerType=4,primaryHoverType=2,"
                                             "availablePointerTypes=4,availableHoverTypes=2");
        QTest::newRow("touch screen") << false << true
                                      << QByteArray("primaryPointerType=2,primaryHoverType=1,"
                                                    "availablePointerTypes=2,availableHoverTypes=1");
        QTest::newRow("both") << true << true
                              << QByteArray("primaryPointerType=4,primaryHoverType=2,"
                                            "availablePointerTypes=6,availableHoverTypes=3");
    }

    void settings()
    {
        QFETCH(bool, mouse);
        QFETCH(bool, touch);
        QTEST(engineSettingOf({mouse, touch}), "setting");
    }

    void thereIsAlwaysOne()
    {
        const PointingDevices devices = PointingDevices::present();
        QVERIFY(devices.mouse || devices.touch);
    }
};

QTEST_MAIN(TestPointingDevices)
#include "tst_pointingdevices.moc"
