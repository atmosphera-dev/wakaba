// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "platform.h"

#include <QTest>

using namespace wakaba;

class TestPlatform : public QObject
{
    Q_OBJECT

private slots:
    void displayBackend_data()
    {
        QTest::addColumn<QString>("display");
        QTest::addColumn<QByteArray>("backend");

        QTest::newRow("X server") << QStringLiteral(":0") << QByteArray("x11");
        QTest::newRow("empty") << QString() << QByteArray("headless");
    }

    void displayBackend()
    {
        QFETCH(QString, display);
        QProcessEnvironment environment;
        environment.insert(QStringLiteral("WAYLAND_DISPLAY"), QStringLiteral("wayland-1"));
        environment.insert(QStringLiteral("DISPLAY"), display);
        QTEST(platform::displayBackend(environment), "backend");
    }

    void displayBackendWithoutVariable()
    {
        QCOMPARE(platform::displayBackend(QProcessEnvironment()), "headless");
    }
};

QTEST_GUILESS_MAIN(TestPlatform)
#include "tst_platform.moc"
