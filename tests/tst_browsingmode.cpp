// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "browsingmode.h"

#include <QTest>

using namespace wakaba;

class TestBrowsingMode : public QObject
{
    Q_OBJECT

private slots:
    void modes_data()
    {
        QTest::addColumn<BrowsingMode>("mode");
        QTest::addColumn<bool>("session");
        QTest::addColumn<bool>("disk");

        QTest::newRow("no profile") << BrowsingMode::NoProfile << false << false;
        QTest::newRow("guest") << BrowsingMode::Guest << true << false;
        QTest::newRow("password profile") << BrowsingMode::PasswordProfile << true << true;
    }

    void modes()
    {
        QFETCH(BrowsingMode, mode);
        QTEST(hasSession(mode), "session");
        QTEST(writesToDisk(mode), "disk");
    }
};

QTEST_GUILESS_MAIN(TestBrowsingMode)
#include "tst_browsingmode.moc"
