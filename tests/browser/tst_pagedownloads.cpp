// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pagedownloads.h"

#include <QTest>

using namespace wakaba;

class TestPageDownloads : public QObject
{
    Q_OBJECT

private slots:
    void problems_data()
    {
        QTest::addColumn<cef_download_interrupt_reason_t>("reason");
        QTest::addColumn<SaveProblem>("problem");

        QTest::newRow("full disk")
                << CEF_DOWNLOAD_INTERRUPT_REASON_FILE_NO_SPACE << SaveProblem::DiskFull;
        QTest::newRow("no permission")
                << CEF_DOWNLOAD_INTERRUPT_REASON_FILE_ACCESS_DENIED << SaveProblem::NotAllowed;
        QTest::newRow("long name")
                << CEF_DOWNLOAD_INTERRUPT_REASON_FILE_NAME_TOO_LONG << SaveProblem::NameTooLong;
        QTest::newRow("large file")
                << CEF_DOWNLOAD_INTERRUPT_REASON_FILE_TOO_LARGE << SaveProblem::FileTooLarge;
        QTest::newRow("offline") << CEF_DOWNLOAD_INTERRUPT_REASON_NETWORK_DISCONNECTED
                                 << SaveProblem::ConnectionLost;
        QTest::newRow("cut short") << CEF_DOWNLOAD_INTERRUPT_REASON_SERVER_CONTENT_LENGTH_MISMATCH
                                   << SaveProblem::ConnectionLost;
        QTest::newRow("refused") << CEF_DOWNLOAD_INTERRUPT_REASON_SERVER_FORBIDDEN
                                 << SaveProblem::SiteFailed;
        QTest::newRow("bad certificate")
                << CEF_DOWNLOAD_INTERRUPT_REASON_SERVER_CERT_PROBLEM << SaveProblem::SiteFailed;
        QTest::newRow("anything else") << CEF_DOWNLOAD_INTERRUPT_REASON_CRASH << SaveProblem::Other;
    }

    void problems()
    {
        QFETCH(cef_download_interrupt_reason_t, reason);
        QTEST(saveProblem(reason), "problem");
    }

    void withoutList()
    {
        PageDownloads downloads;
        QVERIFY(!downloads.canAsk());
        QVERIFY(!downloads.needPage());
        downloads.pageGone();
        {
            DownloadList list(QStringList{});
            downloads.setList(&list);
            QVERIFY(downloads.canAsk());
        }
        QVERIFY(!downloads.canAsk());
    }

    void startingOver()
    {
        PageDownloads downloads;
        DownloadList list(QStringList{});
        downloads.setList(&list);
        downloads.startOver();
        QVERIFY(downloads.canAsk());
    }

    void closedForNew()
    {
        PageDownloads downloads;
        DownloadList list(QStringList{});
        downloads.setList(&list);
        downloads.closeForNew();
        QVERIFY(!downloads.canAsk());
        QVERIFY(!downloads.needPage());
    }
};

QTEST_GUILESS_MAIN(TestPageDownloads)
#include "tst_pagedownloads.moc"
