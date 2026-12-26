// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "siteaddress.h"

#include <QTest>
#include <QUrl>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestSiteAddress : public QObject
{
    Q_OBJECT

private slots:
    void addresses_data()
    {
        QTest::addColumn<QString>("site");
        QTest::addColumn<QString>("address");
        QTest::newRow("domain") << u"wikipedia.org"_s << u"https://wikipedia.org/"_s;
        QTest::newRow("IPv4") << u"127.0.0.1"_s << u"https://127.0.0.1/"_s;
        QTest::newRow("IPv6") << u"::1"_s << u"https://[::1]/"_s;
        QTest::newRow("IPv6 in brackets") << u"[::1]"_s << u"https://[::1]/"_s;
    }

    void addresses()
    {
        QFETCH(QString, site);
        QFETCH(QString, address);
        QCOMPARE(addressOfSite(site), address);
        QVERIFY(QUrl(addressOfSite(site)).isValid());
    }
};

QTEST_GUILESS_MAIN(TestSiteAddress)
#include "tst_siteaddress.moc"
