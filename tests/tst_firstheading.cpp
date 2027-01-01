// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "domtree.h"
#include "fakepage.h"
#include "firstheading.h"

#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestFirstHeading : public QObject
{
    Q_OBJECT

private slots:
    void heading_data()
    {
        QTest::addColumn<QString>("body");
        QTest::addColumn<QString>("expected");

        QTest::newRow("plain") << u"<h1>One</h1>"_s << u"<h1>One</h1>"_s;
        QTest::newRow("none") << u"<p>One</p>"_s << QString();
        QTest::newRow("the first, not the largest")
                << u"<div><p>x</p><h3>Three</h3></div><h1>One</h1>"_s << u"<h3>Three</h3>"_s;
        QTest::newRow("without attributes") << u"<h1 class='big'>One <b id='b'>two</b> three</h1>"_s
                                            << u"<h1>One two three</h1>"_s;
        QTest::newRow("on one line") << u"<h2>\n  One\n  two\n</h2>"_s << u"<h2>One two</h2>"_s;
        QTest::newRow("without text") << u"<h1><img></img></h1><h2>Two</h2>"_s << u"<h2>Two</h2>"_s;
        QTest::newRow("no heading")
                << u"<hr></hr><h7>Seven</h7><header>Top</header>"_s << QString();
        QTest::newRow("%") << u"<h1>%2 of %1</h1>"_s << u"<h1>%2 of %1</h1>"_s;
    }
    void heading()
    {
        QFETCH(QString, body);
        const FakePage page(u"<!DOCTYPE html><html><head><title>T</title></head><body>"_s + body
                            + u"</body></html>"_s);
        DomTree tree;
        tree.setDocument(page.document());
        QTEST(firstHeading(tree), "expected");
    }

    void noPage() { QCOMPARE(firstHeading(DomTree()), QString()); }
};

QTEST_GUILESS_MAIN(TestFirstHeading)
#include "tst_firstheading.moc"
