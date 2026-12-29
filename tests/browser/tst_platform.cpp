// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "platform.h"

#include <QTest>

#include <csignal>
#include <memory>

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

    void askedToEnd_data()
    {
        QTest::addColumn<int>("signal");
        QTest::newRow("end of the session") << SIGTERM;
        QTest::newRow("terminal closed") << SIGHUP;
        QTest::newRow("Ctrl+C") << SIGINT;
    }

    void askedToEnd()
    {
        QFETCH(int, signal);
        int asked = 0;
        auto context = std::make_unique<QObject>();
        platform::whenAskedToEnd(context.get(), [&] { ++asked; });
        raise(signal);
        // Not from inside of the signal.
        QCOMPARE(asked, 0);
        QTRY_COMPARE(asked, 1);
        // Whoever insists changes nothing, also when the program is ending already.
        raise(signal);
        QCoreApplication::processEvents();
        QCOMPARE(asked, 1);
        context.reset();
        raise(signal);
        QCoreApplication::processEvents();
        QCOMPARE(asked, 1);
    }

    void displayBackendWithoutVariable()
    {
        QCOMPARE(platform::displayBackend(QProcessEnvironment()), "headless");
    }

    void keyPlaces_data()
    {
        QTest::addColumn<quint32>("scanCode");
        QTest::addColumn<int>("code");

        QTest::newRow("1") << 10u << int('1');
        QTest::newRow("0") << 19u << int('0');
        QTest::newRow("Q") << 24u << int('Q');
        QTest::newRow("A") << 38u << int('A');
        QTest::newRow("M") << 58u << int('M');
        QTest::newRow("semicolon") << 47u << 0xba;
        QTest::newRow("slash") << 61u << 0xbf;
        QTest::newRow("key next to left Shift") << 94u << 0xe2;
    }

    void keyPlaces()
    {
        QFETCH(quint32, scanCode);
        const auto code = platform::windowsKeyCodeAt(scanCode);
        QVERIFY(code);
        QTEST(*code, "code");
    }

    void otherKeysHaveNoPlace()
    {
        for (const quint32 scanCode : {0u, 9u, 22u, 23u, 36u, 50u, 65u, 1000u})
            QVERIFY(!platform::windowsKeyCodeAt(scanCode));
    }

    void keySides()
    {
        using platform::KeySide;
        for (const quint32 scanCode : {37u, 50u, 64u, 133u})
            QCOMPARE(platform::keySide(scanCode), KeySide::Left);
        for (const quint32 scanCode : {62u, 105u, 108u, 134u})
            QCOMPARE(platform::keySide(scanCode), KeySide::Right);
        for (const quint32 scanCode : {0u, 38u})
            QCOMPARE(platform::keySide(scanCode), KeySide::None);
    }
};

QTEST_GUILESS_MAIN(TestPlatform)
#include "tst_platform.moc"
