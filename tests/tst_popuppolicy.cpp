// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "popuppolicy.h"

#include <QTest>

using namespace wakaba;

class TestPopupPolicy : public QObject
{
    Q_OBJECT

private slots:
    void decision_data()
    {
        QTest::addColumn<bool>("userGesture");
        QTest::addColumn<bool>("hasSize");
        QTest::addColumn<PopupAction>("action");

        QTest::newRow("click") << true << false << PopupAction::OpenTab;
        QTest::newRow("click, sized") << true << true << PopupAction::OpenLinkedTab;
        QTest::newRow("no click") << false << false << PopupAction::Block;
        QTest::newRow("no click, sized") << false << true << PopupAction::Block;
    }

    void decision()
    {
        QFETCH(bool, userGesture);
        QFETCH(bool, hasSize);
        QTEST(decidePopup(userGesture, hasSize), "action");
    }

    void notice_data()
    {
        QTest::addColumn<PopupAction>("action");
        QTest::addColumn<bool>("enabled");
        QTest::addColumn<bool>("shown");

        QTest::newRow("tab, on") << PopupAction::OpenTab << true << false;
        QTest::newRow("tab, off") << PopupAction::OpenTab << false << false;
        QTest::newRow("linked tab, on") << PopupAction::OpenLinkedTab << true << false;
        QTest::newRow("linked tab, off") << PopupAction::OpenLinkedTab << false << false;
        QTest::newRow("block, on") << PopupAction::Block << true << true;
        QTest::newRow("block, off") << PopupAction::Block << false << false;
    }

    void notice()
    {
        QFETCH(PopupAction, action);
        QFETCH(bool, enabled);
        QTEST(showBlockedNotice(action, enabled), "shown");
    }
};

QTEST_GUILESS_MAIN(TestPopupPolicy)
#include "tst_popuppolicy.moc"
