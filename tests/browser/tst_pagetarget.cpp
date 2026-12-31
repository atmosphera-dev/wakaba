// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pagetarget.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>
#include <QSignalSpy>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestPageTarget : public QObject
{
    Q_OBJECT

private:
    QStringList m_done;

    PageTarget::Actions actions()
    {
        return {.copy = [this] { m_done << u"copy"_s; },
                .paste = [this] { m_done << u"paste"_s; },
                .readPicture = [](const auto &done) { done("picture"); },
                .ended = [this] { m_done << u"ended"_s; }};
    }

private slots:
    void init() { m_done.clear(); }

    void links()
    {
        QCOMPARE(webLink(u"https://example.org/a b"_s).host(), u"example.org"_s);
        QVERIFY(!webLink(u"http://127.0.0.1:1/"_s).isEmpty());
        for (const QString &other : {u"javascript:alert(1)"_s, u"file:///etc/passwd"_s,
                                     u"chrome://version"_s, u"mailto:a@b.example"_s, QString()})
            QVERIFY(webLink(other).isEmpty());
    }

    void followingALink()
    {
        PageTarget target;
        target.ask({.link = QUrl(u"https://example.org/"_s)}, actions());
        QVERIFY(target.hasLink() && !target.canFollow());
        target.ask({.link = QUrl(u"https://example.org/"_s), .canFollow = true}, actions());
        QVERIFY(target.hasLink() && target.canFollow());
        // Nothing else has an address to go to.
        target.ask({.canFollow = true}, actions());
        QVERIFY(!target.hasLink() && !target.canFollow());
    }

    void onlyWhatIsThere()
    {
        PageTarget target;
        QSignalSpy asked(&target, &PageTarget::asked);
        target.copy();
        target.copyPicture();
        target.ask({.position = {3, 4}}, actions());
        QVERIFY(target.isActive());
        QCOMPARE(asked.size(), 1);
        QCOMPARE(target.position(), QPointF(3, 4));
        QGuiApplication::clipboard()->setText(u"before"_s);
        target.copy();
        target.paste();
        target.copyLink();
        target.copyPicture();
        QCOMPARE(m_done, QStringList());
        QCOMPARE(QGuiApplication::clipboard()->text(), u"before"_s);
    }

    void copies()
    {
        PageTarget target;
        target.ask({.link = QUrl(u"https://example.org/\u0432?a=%20"_s),
                    .hasPicture = true,
                    .canCopy = true,
                    .takesText = true,
                    .canPaste = true},
                   actions());
        // The menu closes first, then does what was chosen.
        target.close();
        QVERIFY(!target.isActive());
        target.copy();
        target.paste();
        QCOMPARE(m_done, QStringList({u"ended"_s, u"copy"_s, u"paste"_s}));
        target.copyLink();
        QCOMPARE(QGuiApplication::clipboard()->text(), u"https://example.org/%D0%B2?a=%20"_s);
        target.copyPicture();
        QCOMPARE(QGuiApplication::clipboard()->mimeData()->data(u"image/png"_s), "picture");
    }

    void endsOnce()
    {
        {
            PageTarget target;
            target.ask({}, actions());
            target.ask({}, actions());
            QCOMPARE(m_done.size(), 1);
            target.forget();
            target.close();
            QCOMPARE(m_done.size(), 2);
            target.ask({}, actions());
        }
        QCOMPARE(m_done.size(), 3);
    }
};

QTEST_MAIN(TestPageTarget)
#include "tst_pagetarget.moc"
