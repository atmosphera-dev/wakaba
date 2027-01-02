// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "startpage.h"

#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestStartPage : public QObject
{
    Q_OBJECT

private:
    const QUrl m_page = StartPage::address();
    const QUrl m_picture = m_page.resolved(QUrl(u"picture.png"_s));
    using Asker = StartPage::Asker;

private slots:
    void whatIsThere()
    {
        StartPage page;
        QVERIFY(!page.exists());
        QVERIFY(!page.fileAt(m_page, Asker::View));
        QVERIFY(page.setUsual("<h1>As it comes</h1>", "picture"));
        QVERIFY(!page.setUsual("<h1>As it comes</h1>", "picture"));
        QVERIFY(page.exists());
        QCOMPARE(page.fileAt(m_page, Asker::View)->data, "\xef\xbb\xbf<h1>As it comes</h1>"_ba);
        QCOMPARE(page.fileAt(m_page, Asker::View)->type, "text/html");
        QCOMPARE(page.fileAt(m_picture, Asker::Page)->data, "picture"_ba);

        // What was saved counts, and the picture stays the one of the profile.
        QVERIFY(page.setSaved("<h1>Mine</h1>"));
        QVERIFY(!page.setSaved("<h1>Mine</h1>"));
        QVERIFY(page.setUsual("<h1>Another handle</h1>", "another"));
        QCOMPARE(page.html(), "<h1>Mine</h1>"_ba);
        QCOMPARE(page.fileAt(m_picture, Asker::Page)->data, "another"_ba);
        QVERIFY(page.setSaved({}));
        QCOMPARE(page.html(), "<h1>Another handle</h1>"_ba);

        page.clear();
        QVERIFY(!page.exists() && !page.fileAt(m_page, Asker::View)
                && !page.fileAt(m_picture, Asker::Page));
    }

    void filesBesideIt()
    {
        StartPage page;
        page.setUsual("<h1>x</h1>", "picture");
        const auto isThere = [&](const QString &name) {
            return page.fileAt(m_page.resolved(QUrl(name)), Asker::Page).has_value();
        };
        QVERIFY(isThere(u"WakabaSans.ttf"_s) && isThere(u"WakabaSerif.ttf"_s));
        QVERIFY(!isThere(u"other.png"_s) && !isThere(u"a/picture.png"_s));
        QVERIFY(!isThere(u"../pages/start.html"_s));
    }

    // Nobody else gets anything.
    void others()
    {
        StartPage page;
        page.setUsual("<h1>x</h1>", "picture");
        QVERIFY(!page.fileAt(m_picture, Asker::Other) && !page.fileAt(m_page, Asker::Other));
        QVERIFY(!page.fileAt(m_page, Asker::Page) && !page.fileAt(m_picture, Asker::View));
        for (const char *address :
             {"page://other/", "page://start/x", "https://start/", "wakaba:start"})
            QVERIFY(!page.fileAt(QUrl(QString::fromLatin1(address)), Asker::View));
    }

    void isNear()
    {
        QVERIFY(StartPage::isNear(m_page) && StartPage::isNear(m_picture));
        QVERIFY(StartPage::isNear(QUrl(u"page://other/"_s)));
        QVERIFY(!StartPage::isNear(QUrl(u"https://start/"_s)) && !StartPage::isNear(QUrl()));
    }
};

QTEST_GUILESS_MAIN(TestStartPage)
#include "tst_startpage.moc"
