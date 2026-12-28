// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "openpages.h"
#include "pageclient.h"

#include <QTest>

using namespace wakaba;

class TestPageClient : public QObject
{
    Q_OBJECT

private slots:
    void closeCause_data()
    {
        QTest::addColumn<bool>("requested");
        QTest::newRow("native-retirement") << false;
        QTest::newRow("requested-or-scripted-close") << true;
    }
    void closeCause()
    {
        QFETCH(bool, requested);
        OpenPages pages;
        QList<bool> answers;
        PageClient::Callbacks callbacks;
        callbacks.closed = [&](bool wanted) { answers.append(wanted); };
        CefRefPtr<PageClient> client = new PageClient(callbacks, {}, &pages, nullptr);
        if (requested)
            QVERIFY(!client->DoClose(nullptr));
        client->OnBeforeClose(nullptr);
        QCOMPARE(answers, QList<bool>{requested});
    }
};

QTEST_GUILESS_MAIN(TestPageClient)
#include "tst_pageclient.moc"
