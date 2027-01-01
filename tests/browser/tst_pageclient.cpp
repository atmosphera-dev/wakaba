// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "openpages.h"
#include "pageclient.h"

#include <QTest>

using namespace wakaba;

namespace {

class PermissionAnswer : public CefPermissionPromptCallback
{
public:
    void Continue(cef_permission_request_result_t result) override { given.append(result); }

    QList<int> given;

    IMPLEMENT_REFCOUNTING(PermissionAnswer);
};

} // namespace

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

    // Alloy then answers by itself, and stores nothing.
    void permissionQuestions_data()
    {
        QTest::addColumn<uint32_t>("asked");
        QTest::addColumn<bool>("listens");
        QTest::addColumn<bool>("allowed");
        constexpr uint32_t several = CEF_PERMISSION_TYPE_MULTIPLE_DOWNLOADS;
        QTest::newRow("several downloads") << several << true << true;
        QTest::newRow("several downloads without a list") << several << false << false;
        QTest::newRow("unnamed") << uint32_t(0) << true << false;
        QTest::newRow("location") << uint32_t(CEF_PERMISSION_TYPE_GEOLOCATION) << true << false;
        QTest::newRow("with another one")
                << (several | CEF_PERMISSION_TYPE_CLIPBOARD) << true << false;
    }
    void permissionQuestions()
    {
        QFETCH(uint32_t, asked);
        QFETCH(bool, listens);
        QFETCH(bool, allowed);
        OpenPages pages;
        DownloadList list(QStringList{});
        PageClient::Callbacks callbacks;
        callbacks.inUse = [] { return true; };
        CefRefPtr<PageClient> client = new PageClient(callbacks, {}, &pages, nullptr);
        client->setDownloads(listens ? &list : nullptr);
        CefRefPtr<PermissionAnswer> answer = new PermissionAnswer;
        QCOMPARE(client->OnShowPermissionPrompt(nullptr, 1, "https://wikipedia.org", asked, answer),
                 allowed);
        QCOMPARE(answer->given, allowed ? QList<int>{CEF_PERMISSION_RESULT_ACCEPT} : QList<int>());
    }
};

QTEST_GUILESS_MAIN(TestPageClient)
#include "tst_pageclient.moc"
