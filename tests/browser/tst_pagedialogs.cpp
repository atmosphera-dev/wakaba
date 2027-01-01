// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pagedialogs.h"

#include <QSignalSpy>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;
using Kind = PageDialogs::Kind;

class TestPageDialogs : public QObject
{
    Q_OBJECT

private:
    QStringList m_answers;

    PageDialogs::Answer answer(const QString &name = {})
    {
        return [this, name](bool accepted, const QString &text) {
            m_answers << name + (accepted ? u"yes "_s : u"no "_s) + text;
        };
    }
    bool ask(PageDialogs &dialogs, Kind kind = Kind::Alert)
    {
        return dialogs.ask(kind, u"example.org"_s, u"Hello"_s, u"volcano"_s, answer());
    }

private slots:
    void init() { m_answers.clear(); }

    void siteNames_data()
    {
        QTest::addColumn<QString>("address");
        QTest::addColumn<QString>("name");

        QTest::newRow("https") << u"https://en.example.org/wiki?a=b"_s << u"en.example.org"_s;
        QTest::newRow("usual port") << u"http://example.org:80/"_s << u"example.org"_s;
        QTest::newRow("other port") << u"http://127.0.0.1:8080/x"_s << u"127.0.0.1:8080"_s;
        QTest::newRow("port of the other") << u"http://a.example:443/"_s << u"a.example:443"_s;
        QTest::newRow("IPv6") << u"http://[::1]:8080/"_s << u"[::1]:8080"_s;
        QTest::newRow("name as password")
                << u"https://example.org@evil.example/"_s << u"evil.example"_s;
        QTest::newRow("lookalike letters")
                << u"https://\u0430pple.example/"_s << u"xn--pple-43d.example"_s;
        QTest::newRow("blob") << u"blob:https://example.org:81/1-2"_s << u"example.org:81"_s;
        QTest::newRow("no site") << u"about:srcdoc"_s << QString();
        QTest::newRow("data") << u"data:text/html,hello"_s << QString();
        QTest::newRow("nothing") << QString() << QString();
    }

    void siteNames()
    {
        QFETCH(QString, address);
        QTEST(siteName(QUrl(address)), "name");
    }

    void askingSites()
    {
        const QUrl nothing(u"about:blank"_s);
        const QUrl inPlace(u"about:srcdoc"_s);
        const QUrl advert(u"https://advert.example/x"_s);
        QList<PageFrame> frames{{QUrl(u"https://page.example/"_s)}, {advert, 0}, {inPlace, 0}};
        QCOMPARE(askingSite(advert, frames), u"advert.example"_s);
        QCOMPARE(askingSite(inPlace, frames), u"page.example"_s);
        // Around it are only frames without a site, and then the page.
        frames << PageFrame{nothing, 2};
        QCOMPARE(askingSite(nothing, frames), u"page.example"_s);
        // The page can put something of its own in there too, so it isn't surely the advert.
        frames << PageFrame{nothing, 1};
        QCOMPARE(askingSite(nothing, frames), QString());
        QCOMPARE(askingSite(inPlace, frames), u"page.example"_s);

        QCOMPARE(askingSite(nothing, {{nothing}}), QString());
        QCOMPARE(askingSite(nothing, {}), QString());
    }

    void messages()
    {
        QCOMPARE(shownMessage(u"Two\nlines\tand <b>"_s), u"Two\nlines\tand <b>"_s);
        QCOMPARE(shownMessage(u"a\u202eb\u2066c\u200fd\u0007e\r"_s), u"abcde"_s);
        const QString cut = shownMessage(QString(1000000, u'x'));
        QCOMPARE(cut.size(), 2003);
        QVERIFY(cut.endsWith(u"x..."));
        // Two units for each letter, and the limit falls between them.
        const QString volcano = QString::fromUtf8("\xF0\x9F\x8C\x8B");
        QVERIFY(shownMessage(u"x"_s + volcano.repeated(2000)).endsWith(volcano + u"..."_s));
    }

    void answers()
    {
        PageDialogs dialogs;
        QSignalSpy changed(&dialogs, &PageDialogs::changed);
        QVERIFY(ask(dialogs, Kind::Prompt));
        QCOMPARE(dialogs.kind(), Kind::Prompt);
        QCOMPARE(dialogs.site(), u"example.org"_s);
        QCOMPARE(dialogs.message(), u"Hello"_s);
        QCOMPARE(dialogs.suggestion(), u"volcano"_s);
        QCOMPARE(changed.size(), 1);
        QVERIFY(m_answers.isEmpty());

        dialogs.accept(u"lava"_s);
        QCOMPARE(dialogs.kind(), Kind::None);
        QCOMPARE(changed.size(), 2);
        // Only the first answer counts.
        dialogs.accept(u"ash"_s);
        dialogs.dismiss();
        QCOMPARE(m_answers, {u"yes lava"_s});

        QVERIFY(ask(dialogs, Kind::Confirm));
        dialogs.dismiss();
        QCOMPARE(m_answers.last(), u"no "_s);
    }

    void askingAgainInsideTheAnswer()
    {
        PageDialogs dialogs;
        dialogs.ask(Kind::Alert, {}, u"first"_s, {}, [&](bool, const QString &) {
            QVERIFY(dialogs.ask(Kind::Alert, {}, u"second"_s, {}, answer()));
        });
        dialogs.accept();
        QCOMPARE(dialogs.message(), u"second"_s);
    }

    void silence()
    {
        PageDialogs dialogs;
        QVERIFY(ask(dialogs));
        QVERIFY(!dialogs.canSilence());
        dialogs.accept();
        QVERIFY(ask(dialogs));
        QVERIFY(dialogs.canSilence());
        dialogs.silence();
        QCOMPARE(m_answers.last(), u"no "_s);
        QVERIFY(!ask(dialogs));
        QCOMPARE(dialogs.kind(), Kind::None);

        // The page can't get around it by loading itself or another page.
        dialogs.pageStarted();
        dialogs.loadingEnded();
        QVERIFY(!ask(dialogs));

        dialogs.leave();
        dialogs.pageStarted();
        QVERIFY(ask(dialogs));
        QVERIFY(!dialogs.canSilence());
    }

    void silenceEndsWithALinkToAnotherSite()
    {
        PageDialogs dialogs;
        ask(dialogs);
        dialogs.silence();
        dialogs.followLink();
        QVERIFY(!ask(dialogs));
        dialogs.pageStarted();
        QVERIFY(ask(dialogs));
    }

    // Otherwise a page that loads itself after each message could go on for ever.
    void countingGoesOnInTheNextPage()
    {
        PageDialogs dialogs;
        ask(dialogs);
        dialogs.accept();
        dialogs.pageStarted();
        ask(dialogs);
        QVERIFY(dialogs.canSilence());
    }

    void leavingIsNotHeldUp()
    {
        PageDialogs dialogs;
        // Before the page hears the answer and goes on.
        connect(&dialogs, &PageDialogs::endScriptWanted, this, [this] { m_answers << u"end"_s; });
        dialogs.leave();
        dialogs.loadingEnded();
        QCOMPARE(m_answers, QStringList());
        ask(dialogs);
        dialogs.leave();
        QCOMPARE(m_answers, QStringList({u"end"_s, u"no "_s}));
        QVERIFY(!ask(dialogs));
        // It went nowhere, for example because it was stopped.
        dialogs.loadingEnded();
        QVERIFY(ask(dialogs));
    }

    // The page had nothing against it, but something else did.
    void stayingAfterAll()
    {
        PageDialogs dialogs;
        QSignalSpy stayed(&dialogs, &PageDialogs::stayed);
        dialogs.leave(true);
        QVERIFY(!ask(dialogs));
        dialogs.stay();
        QVERIFY(ask(dialogs));
        dialogs.accept();
        dialogs.askToLeave(false, [](bool, const QString &) { });
        QCOMPARE(dialogs.kind(), Kind::Leave);
        QCOMPARE(stayed.size(), 0);
    }

    // Wakaba goes elsewhere instead of where the kid went.
    void agreedToLeaveOnlyOnce()
    {
        PageDialogs dialogs;
        // Nobody was asked yet.
        dialogs.redirected();
        dialogs.askToLeave(false, answer(u"leave: "_s));
        QCOMPARE(dialogs.kind(), Kind::Leave);
        dialogs.accept();
        dialogs.redirected();
        dialogs.askToLeave(false, answer(u"again: "_s));
        QCOMPARE(dialogs.kind(), Kind::None);
        QCOMPARE(m_answers, QStringList({u"leave: yes "_s, u"again: yes "_s}));

        // For this once.
        dialogs.askToLeave(false, answer(u"later: "_s));
        QCOMPARE(dialogs.kind(), Kind::Leave);
        dialogs.dismiss();
        dialogs.redirected();
        dialogs.askToLeave(false, answer(u"no: "_s));
        QCOMPARE(dialogs.kind(), Kind::Leave);
        dialogs.accept();
        dialogs.redirected();
        dialogs.pageStarted();
        dialogs.askToLeave(false, answer(u"new page: "_s));
        QCOMPARE(dialogs.kind(), Kind::Leave);
    }

    void leaving_data()
    {
        QTest::addColumn<bool>("closing");
        QTest::addColumn<bool>("isReload");
        QTest::addColumn<Kind>("kind");

        QTest::newRow("leave") << false << false << Kind::Leave;
        QTest::newRow("reload") << false << true << Kind::Reload;
        QTest::newRow("close") << true << false << Kind::Close;
    }

    void leaving()
    {
        QFETCH(bool, closing);
        QFETCH(bool, isReload);
        PageDialogs dialogs;
        QSignalSpy stayed(&dialogs, &PageDialogs::stayed);
        ask(dialogs);
        dialogs.accept();
        ask(dialogs);
        dialogs.silence();
        dialogs.leave(closing);

        // Silence is about messages. This is about what the kid typed.
        dialogs.askToLeave(isReload, answer(u"leave: "_s));
        QTEST(dialogs.kind(), "kind");
        QVERIFY(!dialogs.canSilence());
        dialogs.dismiss();
        QCOMPARE(m_answers.last(), u"leave: no "_s);
        QCOMPARE(stayed.size(), closing ? 1 : 0);
        // The page is the same, so it stays silent.
        QVERIFY(!ask(dialogs));

        dialogs.leave(closing);
        dialogs.askToLeave(isReload, answer(u"leave: "_s));
        dialogs.accept();
        QCOMPARE(m_answers.last(), u"leave: yes "_s);
        QCOMPARE(stayed.size(), closing ? 1 : 0);
    }

    void withdrawn()
    {
        PageDialogs dialogs;
        ask(dialogs);
        dialogs.withdraw();
        QCOMPARE(dialogs.kind(), Kind::None);
        QVERIFY(m_answers.isEmpty());
    }

    void answeredAtTheEnd()
    {
        {
            PageDialogs dialogs;
            ask(dialogs);
        }
        QCOMPARE(m_answers, {u"no "_s});
    }

    void endingSettlesTheQuestion_data()
    {
        QTest::addColumn<Kind>("kind");
        QTest::addColumn<bool>("accepted");
        QTest::addRow("alert") << Kind::Alert << false;
        QTest::addRow("confirm is cancelled, not confirmed") << Kind::Confirm << false;
        QTest::addRow("prompt is cancelled, no text supplied") << Kind::Prompt << false;
        QTest::addRow("leave ends with the page, not a user choice") << Kind::Leave << true;
        QTest::addRow("reload ends with the page, not a user choice") << Kind::Reload << true;
        QTest::addRow("close ends with the page, not a user choice") << Kind::Close << true;
    }

    void endingSettlesTheQuestion()
    {
        QFETCH(Kind, kind);
        QFETCH(bool, accepted);
        for (const bool explicitEnd : {false, true}) {
            m_answers.clear();
            {
                PageDialogs dialogs;
                QSignalSpy stayed(&dialogs, &PageDialogs::stayed);
                QSignalSpy changed(&dialogs, &PageDialogs::changed);
                connect(&dialogs, &PageDialogs::endScriptWanted, this,
                        [this] { m_answers << u"end script"_s; });
                if (accepted) {
                    dialogs.leave(kind == Kind::Close);
                    dialogs.askToLeave(kind == Kind::Reload, answer());
                } else {
                    QVERIFY(ask(dialogs, kind));
                }
                QCOMPARE(dialogs.kind(), kind);
                changed.clear();
                if (explicitEnd) {
                    dialogs.end();
                    dialogs.end();
                    QCOMPARE(dialogs.kind(), Kind::None);
                    QVERIFY(!ask(dialogs));
                    QCOMPARE(stayed.size(), 0);
                    QCOMPARE(changed.size(), 0);
                }
            }
            const QStringList expected =
                    accepted ? QStringList{u"yes "_s} : QStringList{u"end script"_s, u"no "_s};
            QCOMPARE(m_answers, expected);
        }
    }

    void refusedOnes()
    {
        PageDialogs dialogs;
        QSignalSpy refused(&dialogs, &PageDialogs::refused);
        connect(&dialogs, &PageDialogs::silenced, this, [this] { m_answers << u"silenced"_s; });
        ask(dialogs);
        dialogs.silence();
        // Before the page hears the answer and goes on.
        QCOMPARE(m_answers, QStringList({u"silenced"_s, u"no "_s}));
        QCOMPARE(refused.size(), 0);
        ask(dialogs);
        QCOMPARE(refused.size(), 1);
    }

    void stopping()
    {
        PageDialogs dialogs;
        QSignalSpy changed(&dialogs, &PageDialogs::stoppingChanged);
        ask(dialogs);
        dialogs.setPageBusy(true);
        dialogs.silence();
        // Most scripts are done before anybody notices.
        QVERIFY(!dialogs.isStopping());
        dialogs.setPageBusy(false);
        QTest::qWait(600);
        QCOMPARE(changed.size(), 0);

        dialogs.setPageBusy(true);
        QTRY_VERIFY(dialogs.isStopping());
        dialogs.setPageBusy(false);
        QVERIFY(!dialogs.isStopping());
        dialogs.setPageBusy(true);
        QTRY_VERIFY(dialogs.isStopping());
        // Also when the kid leaves instead of waiting.
        QSignalSpy ending(&dialogs, &PageDialogs::endScriptWanted);
        dialogs.leave();
        QCOMPARE(ending.size(), 1);
        dialogs.pageStarted();
        QVERIFY(!dialogs.isStopping());
        QCOMPARE(changed.size(), 4);
    }
};

QTEST_GUILESS_MAIN(TestPageDialogs)
#include "tst_pagedialogs.moc"
