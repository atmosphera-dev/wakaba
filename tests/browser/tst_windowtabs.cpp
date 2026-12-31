// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "popuprequest.h"
#include "pageclosing.h"
#include "pagereader.h"
#include "windowtabs.h"

#include <QSignalSpy>
#include <QSignalBlocker>
#include <QTest>

#include <map>
#include <memory>

using namespace wakaba;
using namespace Qt::StringLiterals;

// The tabs with page views that never get an engine.
class TestWindowTabs : public QObject
{
    Q_OBJECT

private:
    struct Setup
    {
        explicit Setup(bool visible = true)
        {
            // As the window does it.
            QObject::connect(&tabs, &WindowTabs::rowsInserted, &tabs,
                             [this, visible](const QModelIndex &, int row) {
                                 const TabId id = idAt(row);
                                 views[id] = std::make_unique<PageView>();
                                 views[id]->setVisible(visible);
                                 tabs.setView(id, views[id].get());
                             });
            tabs.add();
            first = tabs.activeTab();
        }

        TabId idAt(int row) const
        {
            return tabs.index(row).data(TabListModel::IdRole).toLongLong();
        }
        QList<TabId> ids() const
        {
            QList<TabId> result;
            for (int row = 0; row < tabs.rowCount(); ++row)
                result << idAt(row);
            return result;
        }
        QUrl address(TabId tab) const { return views.at(tab)->address(); }
        QString title(int row) const
        {
            return tabs.index(row).data(TabListModel::TitleRole).toString();
        }

        void ask(TabId tab, PopupRequest request) { emit views.at(tab)->popupAsked(&request); }

        std::map<TabId, std::unique_ptr<PageView>> views;
        WindowTabs tabs;
        TabId first = TabListModel::NoTab;
    };

    const QUrl m_a{u"https://a.example/"_s};
    const QUrl m_b{u"https://b.example/"_s};

private slots:
    // Beside the page it is on, and at once in front.
    void linkOfTheActiveTab()
    {
        Setup s;
        s.tabs.add();
        const TabId last = s.tabs.activeTab();
        s.tabs.choose(s.first);
        s.tabs.openLink(m_a);
        const TabId opened = s.tabs.activeTab();
        QCOMPARE(s.ids(), QList<TabId>({s.first, opened, last}));
        QCOMPARE(s.address(opened), m_a);
        QVERIFY(s.address(s.first).isEmpty());
        for (const QString &other :
             {u"javascript:alert(1)"_s, u"data:text/html,x"_s, u"file:///etc/passwd"_s, QString()})
            s.tabs.openLink(QUrl(other));
        QCOMPARE(s.tabs.rowCount(), 3);
    }

    // Programs that were started one after the other don't get ready in that order.
    void startedInThisOrder()
    {
        Setup s;
        s.tabs.noteStarted(s.first, 100);
        const TabId third = s.tabs.addStarted(300);
        QCOMPARE(s.tabs.activeTab(), s.first);
        QVERIFY(!s.tabs.activeStartedAfter(300));
        s.tabs.choose(third);
        const TabId second = s.tabs.addStarted(200);
        QVERIFY(s.tabs.activeStartedAfter(200));
        QCOMPARE(s.ids(), QList<TabId>({s.first, second, third}));
        // Not known when: it comes last, as whatever is opened in the window.
        const TabId unknown = s.tabs.addStarted(0);
        QVERIFY(!s.tabs.activeStartedAfter(0));
        QCOMPARE(s.ids(), QList<TabId>({s.first, second, third, unknown}));
        // Nothing gets in between what the kid has opened since then.
        const TabId late = s.tabs.addStarted(150);
        QCOMPARE(s.ids(), QList<TabId>({s.first, second, third, unknown, late}));
        s.tabs.choose(unknown);
        QVERIFY(!s.tabs.activeStartedAfter(150));
    }

    void interruptedCloseQuestion_data()
    {
        QTest::addColumn<bool>("asking");
        QTest::addColumn<bool>("loading");
        QTest::addColumn<bool>("dialog");
        QTest::addColumn<bool>("repeat");
        for (const bool asking : {false, true}) {
            for (const bool loading : {false, true}) {
                for (const bool dialog : {false, true}) {
                    QTest::addRow("asking=%d loading=%d dialog=%d", asking, loading, dialog)
                            << asking << loading << dialog << (asking && !loading && !dialog);
                }
            }
        }
    }

    void interruptedCloseQuestion()
    {
        QFETCH(bool, asking);
        QFETCH(bool, loading);
        QFETCH(bool, dialog);
        QFETCH(bool, repeat);
        PageCloseQuestion question;
        if (asking)
            question.begin(u"round"_s);
        if (!loading)
            question.loadingChanged(true, false);
        QCOMPARE(question.loadingChanged(loading, dialog),
                 repeat ? PageCloseQuestion::End::Retry : PageCloseQuestion::End::None);
    }

    void aTerminalStateWithoutAStartedQuestionIsNotRetried()
    {
        PageCloseQuestion question;
        question.begin(u"round"_s);
        QCOMPARE(question.loadingChanged(false, false), PageCloseQuestion::End::None);
        QVERIFY(question.mayTimeOut());
    }

    void repeatedInterruptionsRefuseInsteadOfApproving()
    {
        PageCloseQuestion question;
        question.begin(u"round"_s);
        const auto serial = question.serial();
        QCOMPARE(question.loadingChanged(true, false), PageCloseQuestion::End::None);
        QCOMPARE(question.loadingChanged(false, false), PageCloseQuestion::End::Retry);
        QVERIFY(!question.mayTimeOut());
        QVERIFY(question.takeRetry(serial));
        QVERIFY(!question.takeRetry(serial));
        QCOMPARE(question.loadingChanged(true, false), PageCloseQuestion::End::None);
        QCOMPARE(question.loadingChanged(false, false), PageCloseQuestion::End::Refuse);
        QVERIFY(!question.asking());
        QVERIFY(!question.mayTimeOut());
        QVERIFY(!question.takeRetry(serial));
        QVERIFY(!question.current(serial));
    }

    void hungSecondAttemptKeepsTheExistingFallback()
    {
        PageCloseQuestion question;
        question.begin(u"round"_s);
        const auto serial = question.serial();
        question.loadingChanged(true, false);
        QCOMPARE(question.loadingChanged(false, false), PageCloseQuestion::End::Retry);
        QVERIFY(question.takeRetry(serial));
        QCOMPARE(question.loadingChanged(true, false), PageCloseQuestion::End::None);
        // No terminal callback arrives from the hung attempt.
        QVERIFY(question.mayTimeOut());
        question.finish();
        QVERIFY(!question.asking());
        QVERIFY(question.current(serial));
    }

    void cancelledRetryCannotDispatchOrAnswerLater_data()
    {
        QTest::addColumn<bool>("dispatched");
        for (const char *reason : {"cancel", "lock", "page end"}) {
            QTest::addRow("%s before retry", reason) << false;
            QTest::addRow("%s during retry", reason) << true;
        }
    }

    void cancelledRetryCannotDispatchOrAnswerLater()
    {
        QFETCH(bool, dispatched);
        PageCloseQuestion question;
        question.begin(u"old"_s);
        const auto old = question.serial();
        question.loadingChanged(true, false);
        QCOMPARE(question.loadingChanged(false, false), PageCloseQuestion::End::Retry);
        if (dispatched)
            QVERIFY(question.takeRetry(old));
        question.cancel();
        QVERIFY(!question.takeRetry(old));
        QVERIFY(!question.mayTimeOut());
        QCOMPARE(question.loadingChanged(false, false), PageCloseQuestion::End::None);
        question.begin(u"new"_s);
        QVERIFY(question.asking());
        QVERIFY(!question.current(old));
        QVERIFY(!question.takeRetry(old));
        QCOMPARE(question.request(), u"new"_s);
    }

    void aQueuedAnswerCannotCrossCancellation()
    {
        PageCloseQuestion question;
        question.begin(u"old"_s);
        const auto answer = question.serial();
        question.finish();
        QVERIFY(question.current(answer));
        question.cancel();
        question.begin(u"new"_s);
        QVERIFY(!question.current(answer));
    }

    // A document that comes before the answer is heard is asked itself.
    void theQuestionGoesOnWithTheNextDocument_data()
    {
        QTest::addColumn<bool>("answered");
        QTest::newRow("still asking") << false;
        QTest::newRow("answer on its way") << true;
    }

    void theQuestionGoesOnWithTheNextDocument()
    {
        QFETCH(bool, answered);
        PageCloseQuestion question;
        QVERIFY(!question.moveToNextDocument());
        question.begin(u"round"_s);
        const auto first = question.serial();
        question.loadingChanged(true, false);
        if (answered)
            question.answer();
        QVERIFY(question.moveToNextDocument());
        QVERIFY(question.asking());
        QCOMPARE(question.request(), u"round"_s);
        // The last document can't answer for this one, nor does the end of its loading count.
        QVERIFY(!question.current(first));
        QVERIFY(!question.takeAnswer(first));
        QCOMPARE(question.loadingChanged(false, false), PageCloseQuestion::End::None);
        question.answer();
        QVERIFY(question.takeAnswer(question.serial()));
        QVERIFY(!question.takeAnswer(question.serial()));
        QVERIFY(!question.moveToNextDocument());
    }

    void anotherDocumentAllowsNoFurtherRepeat()
    {
        PageCloseQuestion question;
        question.begin(u"round"_s);
        question.loadingChanged(true, false);
        QCOMPARE(question.loadingChanged(false, false), PageCloseQuestion::End::Retry);
        QVERIFY(question.moveToNextDocument());
        QVERIFY(question.mayTimeOut());
        question.loadingChanged(true, false);
        QCOMPARE(question.loadingChanged(false, false), PageCloseQuestion::End::Refuse);
        QVERIFY(!question.moveToNextDocument());
    }

    // The first tab has agreed, the second one is being asked, the third one comes later.
    void newDocumentWhileCollecting_data()
    {
        QTest::addColumn<int>("tab");
        QTest::addColumn<bool>("byTheKid");
        QTest::addColumn<bool>("withdraws");
        QTest::newRow("had agreed") << 0 << true << true;
        QTest::newRow("had agreed, was on its way") << 0 << false << false;
        QTest::newRow("is being asked") << 1 << true << false;
        QTest::newRow("is asked later") << 2 << true << false;
    }

    void newDocumentWhileCollecting()
    {
        QFETCH(int, tab);
        QFETCH(bool, byTheKid);
        QFETCH(bool, withdraws);
        Setup setup;
        setup.tabs.add();
        setup.tabs.add();
        setup.tabs.choose(setup.first);
        const QList<TabId> ids = setup.ids();
        QSignalSpy ready(&setup.tabs, &WindowTabs::mayClose);
        QSignalSpy stayed(&setup.tabs, &WindowTabs::stayed);
        QSignalSpy answers(setup.views.at(ids.at(0)).get(), &PageView::mayClose);
        QSignalBlocker held(setup.views.at(ids.at(1)).get());
        setup.tabs.askToClose(u"round"_s);
        held.unblock();
        if (byTheKid)
            setup.views.at(ids.at(tab))->open(m_a);
        emit setup.views.at(ids.at(tab))->arrived();
        QCOMPARE(stayed.size(), withdraws ? 1 : 0);
        QCOMPARE(ready.size(), 0);
        emit setup.views.at(ids.at(1))->mayClose(answers.last().first().toString());
        QCOMPARE(ready.size(), withdraws ? 0 : 1);
    }

    void newWorkWithdrawsCollectedConsent_data()
    {
        QTest::addColumn<QString>("work");
        QTest::newRow("document") << u"document"_s;
        QTest::newRow("tab") << u"tab"_s;
        QTest::newRow("allowed popup") << u"popup"_s;
        QTest::newRow("blocked popup") << u"blocked"_s;
    }

    void newWorkWithdrawsCollectedConsent()
    {
        QFETCH(QString, work);
        Setup setup;
        QSignalSpy ready(&setup.tabs, &WindowTabs::mayClose);
        QSignalSpy stayed(&setup.tabs, &WindowTabs::stayed);
        setup.tabs.askToClose();
        QCOMPARE(ready.size(), 1);
        if (work == u"document") {
            setup.views.at(setup.first)->open(m_a);
            emit setup.views.at(setup.first)->arrived();
        } else if (work == u"tab") {
            setup.tabs.add();
        } else {
            setup.ask(setup.first, {.address = m_a, .byUser = work == u"popup"});
        }
        QCOMPARE(stayed.size(), work == u"blocked" ? 0 : 1);
    }

    void lastTabWaitsForItsReplacementView()
    {
        WindowTabs tabs;
        tabs.add();
        const TabId ending = tabs.activeTab();
        PageView original;
        tabs.setView(ending, &original);
        QSignalSpy active(&tabs, &WindowTabs::activeTabChanged);
        tabs.requestClose(ending);
        // The replacement row exists, but its delegate has not registered yet.
        QCOMPARE(tabs.rowCount(), 2);
        QCOMPARE(tabs.activeTab(), ending);
        QCOMPARE(active.size(), 0);
        emit original.closed();
        emit original.closed();
        QCoreApplication::sendPostedEvents();
        QCOMPARE(tabs.rowCount(), 2);
        QCOMPARE(tabs.activeTab(), ending);
        const TabId replacement = tabs.index(1).data(TabListModel::IdRole).toLongLong();
        PageView next;
        tabs.setView(replacement, &next);
        QTRY_COMPARE(tabs.rowOf(ending), -1);
        QCOMPARE(tabs.activeTab(), replacement);
        QCOMPARE(tabs.rowCount(), 1);
        QCOMPARE(active.size(), 1);
    }

    void replacementReadinessDoesNotTakeANewerSelection()
    {
        WindowTabs tabs;
        tabs.add();
        const TabId ending = tabs.activeTab();
        PageView original;
        tabs.setView(ending, &original);
        tabs.requestClose(ending);
        const TabId replacement = tabs.index(1).data(TabListModel::IdRole).toLongLong();
        tabs.add();
        const TabId chosen = tabs.activeTab();
        PageView next;
        tabs.setView(replacement, &next);
        QCoreApplication::sendPostedEvents();
        QVERIFY(tabs.rowOf(ending) >= 0);
        QCOMPARE(tabs.activeTab(), chosen);
        PageView chosenView;
        tabs.setView(chosen, &chosenView);
        QTRY_COMPARE(tabs.rowOf(ending), -1);
        QCOMPARE(tabs.activeTab(), chosen);
    }

    void removingAnUnreadyReplacementWaitsForTheNewerSelection()
    {
        WindowTabs tabs;
        tabs.add();
        const TabId ending = tabs.activeTab();
        PageView original;
        tabs.setView(ending, &original);
        tabs.requestClose(ending);
        const TabId replacement = tabs.index(1).data(TabListModel::IdRole).toLongLong();
        tabs.add();
        const TabId chosen = tabs.activeTab();
        tabs.requestClose(replacement);
        QCOMPARE(tabs.rowOf(replacement), -1);
        QVERIFY(tabs.rowOf(ending) >= 0);
        QCOMPARE(tabs.activeTab(), chosen);
        PageView chosenView;
        tabs.setView(chosen, &chosenView);
        QTRY_COMPARE(tabs.rowOf(ending), -1);
        QCOMPARE(tabs.activeTab(), chosen);
    }

    void aReadyNewerSelectionDoesNotWaitForAnUnusedReplacement()
    {
        WindowTabs tabs;
        tabs.add();
        const TabId ending = tabs.activeTab();
        PageView original;
        tabs.setView(ending, &original);
        tabs.requestClose(ending);
        const TabId chosen = tabs.append();
        PageView chosenView;
        tabs.setView(chosen, &chosenView);
        QCoreApplication::sendPostedEvents();
        QVERIFY(tabs.rowOf(ending) >= 0);
        tabs.choose(chosen);
        QTRY_COMPARE(tabs.rowOf(ending), -1);
        QCOMPARE(tabs.activeTab(), chosen);
    }

    void endingAnUnreadyReplacementStillKeepsAPresentedTab()
    {
        WindowTabs tabs;
        tabs.add();
        const TabId ending = tabs.activeTab();
        PageView original;
        tabs.setView(ending, &original);
        tabs.requestClose(ending);
        const TabId replacement = tabs.index(1).data(TabListModel::IdRole).toLongLong();
        tabs.requestClose(replacement);
        QCOMPARE(tabs.rowOf(replacement), -1);
        QCOMPARE(tabs.rowCount(), 2);
        QCOMPARE(tabs.activeTab(), ending);
        PageView next;
        const TabId fresh = tabs.index(1).data(TabListModel::IdRole).toLongLong();
        tabs.setView(fresh, &next);
        QTRY_COMPARE(tabs.rowOf(ending), -1);
        QCOMPARE(tabs.activeTab(), fresh);
    }

    void cancelledPageAnswerCannotApproveANewCollection()
    {
        Setup setup;
        setup.tabs.add();
        const TabId second = setup.tabs.activeTab();
        setup.tabs.choose(setup.first);
        QSignalSpy answers(setup.views.at(setup.first).get(), &PageView::mayClose);
        QSignalSpy ready(&setup.tabs, &WindowTabs::mayClose);
        setup.tabs.askToClose(u"old"_s);
        QCOMPARE(ready.size(), 1);
        const QString oldQuestion = answers.last().first().toString();
        setup.tabs.stay();
        // Hold the second page in the new collection, after the first page answered.
        QSignalBlocker held(setup.views.at(second).get());
        setup.tabs.askToClose(u"new"_s);
        QCOMPARE(ready.size(), 1);
        const QString newQuestion = answers.last().first().toString();
        QVERIFY(oldQuestion != newQuestion);
        held.unblock();
        QMetaObject::invokeMethod(setup.views.at(second).get(), "mayClose", Qt::QueuedConnection,
                                  Q_ARG(QString, oldQuestion));
        QCoreApplication::sendPostedEvents();
        QCOMPARE(ready.size(), 1);
        emit setup.views.at(second)->mayClose(newQuestion);
        QCOMPARE(ready.size(), 2);
        QCOMPARE(ready.last().first().toString(), u"new"_s);
    }

    void replacedViewCannotWithdrawTheCurrentViewsConsent()
    {
        Setup setup;
        PageView replacement;
        setup.tabs.setView(setup.first, &replacement);
        QSignalSpy ready(&setup.tabs, &WindowTabs::mayClose);
        QSignalSpy stayed(&setup.tabs, &WindowTabs::stayed);
        QSignalBlocker held(&replacement);
        setup.tabs.askToClose(u"new"_s);
        held.unblock();
        emit setup.views.at(setup.first)->dialogs()->stayed();
        emit setup.views.at(setup.first)->mayClose(u"1"_s);
        QCOMPARE(stayed.size(), 0);
        QCOMPARE(ready.size(), 0);
    }

    void interruptedPagesWithdrawOnlyTheirOwnRound()
    {
        Setup setup;
        setup.tabs.add();
        const TabId second = setup.tabs.activeTab();
        setup.tabs.choose(setup.first);
        QSignalSpy answers(setup.views.at(setup.first).get(), &PageView::mayClose);
        setup.tabs.askToClose(u"old"_s);
        const QString old = answers.last().first().toString();
        setup.tabs.stay();
        QSignalSpy stayed(&setup.tabs, &WindowTabs::stayed);
        QSignalSpy ready(&setup.tabs, &WindowTabs::mayClose);
        QSignalBlocker held(setup.views.at(second).get());
        setup.tabs.askToClose(u"new"_s);
        const QString current = answers.last().first().toString();
        held.unblock();
        emit setup.views.at(second)->closeRefused(old);
        QCOMPARE(stayed.size(), 0);
        QCOMPARE(ready.size(), 0);
        emit setup.views.at(second)->closeRefused(current);
        QCOMPARE(stayed.size(), 1);
        QCOMPARE(ready.size(), 0);
    }

    void closingPolicy_data()
    {
        QTest::addColumn<QString>("cause");
        QTest::addColumn<bool>("several");
        QTest::addColumn<bool>("shown");
        for (const QString &cause : {u"self"_s, u"opener"_s, u"kid"_s}) {
            for (const bool several : {false, true}) {
                for (const bool shown : {false, true}) {
                    const auto name = u"%1/%2/%3"_s
                                              .arg(cause, several ? u"several"_s : u"one"_s,
                                                   shown ? u"shown"_s : u"hidden"_s)
                                              .toUtf8();
                    QTest::newRow(name.constData()) << cause << several << shown;
                }
            }
        }
    }

    void closingPolicy()
    {
        QFETCH(QString, cause);
        QFETCH(bool, several);
        QFETCH(bool, shown);
        Setup setup(shown);
        TabId ending = setup.first;
        TabId next = TabListModel::NoTab;
        if (several) {
            if (cause == u"opener")
                setup.ask(setup.first, {.address = m_b, .byUser = true, .sized = true});
            else
                setup.tabs.add();
            ending = setup.tabs.activeTab();
            setup.tabs.add();
            next = cause == u"opener" ? setup.first : setup.tabs.activeTab();
            setup.tabs.choose(ending);
        }
        QSignalSpy active(&setup.tabs, &WindowTabs::activeTabChanged);
        QObject guard;
        connect(&setup.tabs, &WindowTabs::rowsRemoved, &guard,
                [&] { QVERIFY(setup.tabs.rowCount() > 0); });
        if (cause == u"kid")
            setup.tabs.requestClose(ending);
        else {
            // Both native script causes arrive at the same page-ended boundary.
            emit setup.views.at(ending)->closed(true);
            QCOMPARE(setup.tabs.activeTab(), ending);
        }
        QTRY_COMPARE(setup.tabs.rowOf(ending), -1);
        QCOMPARE(setup.tabs.rowCount(), several ? 2 : 1);
        QCOMPARE(active.size(), 1);
        if (several) {
            QCOMPARE(setup.tabs.activeTab(), next);
        } else {
            QCOMPARE(setup.address(setup.tabs.activeTab()), QUrl());
            QCOMPARE(setup.title(0), u"New tab"_s);
        }
        QCOMPARE(setup.views.at(setup.tabs.activeTab())->isVisible(), shown);
    }

    void retiredTabsForgetViewsAndIgnoreLatePageSignals()
    {
        Setup setup;
        setup.views.at(setup.first)->open(m_a);
        setup.tabs.add();
        setup.tabs.retire();
        QCOMPARE(setup.tabs.rowCount(), 0);
        QCOMPARE(setup.tabs.activeTab(), TabListModel::NoTab);
        emit setup.views.at(setup.first)->closed();
        emit setup.views.at(setup.first)->titleChanged();
        QCOMPARE(setup.tabs.rowCount(), 0);
    }

    void retiredPageDiscardsPendingAddressAndCannotBeReopened()
    {
        PageView view;
        view.open(m_a, m_b);
        QVERIFY(!view.address().isEmpty());
        QSignalSpy closed(&view, &PageView::closed);
        view.retire();
        QCOMPARE(view.context(), nullptr);
        QVERIFY(view.address().isEmpty());
        QVERIFY(view.shownAddress().isEmpty());
        QVERIFY(view.title().isEmpty());
        QVERIFY(view.isEmpty());
        QCOMPARE(closed.size(), 1);
        view.open(m_a, m_b);
        view.setAddress(m_b);
        view.showNotAnAddress();
        QVERIFY(view.address().isEmpty());
        view.retire();
        QCOMPARE(closed.size(), 1);
    }

    void nativeRetirementReplacesTheTabAfterTheCallback()
    {
        Setup setup;
        const auto old = setup.first;
        connect(&setup.tabs, &WindowTabs::rowsRemoved, &setup.tabs,
                [&] { QCOMPARE(setup.tabs.rowCount(), 1); });
        bool returned = false;
        connect(setup.views.at(old).get(), &PageView::closed, &setup.tabs, [&] {
            // Destructive model changes must not run inside the native callback.
            QCOMPARE(setup.tabs.activeTab(), old);
            QCOMPARE(setup.tabs.rowCount(), 1);
            returned = true;
        });
        setup.views.at(old)->retire();
        QVERIFY(returned);
        QTRY_VERIFY(setup.tabs.activeTab() != old);
        QCOMPARE(setup.tabs.rowCount(), 1);
        QCOMPARE(setup.title(0), u"New tab"_s);
        QVERIFY(setup.address(setup.tabs.activeTab()).isEmpty());
    }

    void queuedNativeRetirementCannotRemoveAReplacementView()
    {
        Setup setup;
        const auto tab = setup.first;
        emit setup.views.at(tab)->closed(false);
        auto replacement = std::make_unique<PageView>();
        setup.tabs.setView(tab, replacement.get());
        QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
        QCOMPARE(setup.tabs.activeTab(), tab);
        QCOMPARE(setup.tabs.rowCount(), 1);
    }

    void queuedNativeRetirementCannotRecreateLockedTabs()
    {
        Setup setup;
        emit setup.views.at(setup.first)->closed(false);
        setup.tabs.retire();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
        QCOMPARE(setup.tabs.rowCount(), 0);
    }

    void shownTabIsIndependentOfTheSourceSide()
    {
        PageReader reader;
        PageView view;
        reader.setView(&view);
        QSignalSpy changed(&reader, &PageReader::shownChanged);
        view.setAwake(false);
        QVERIFY(reader.isShown());
        QCOMPARE(changed.count(), 0);
        reader.setShown(false);
        QVERIFY(!reader.isShown());
        QCOMPARE(changed.count(), 1);
        view.setAwake(true);
        QVERIFY(!reader.isShown());
        reader.setShown(false);
        QCOMPARE(changed.count(), 1);
        reader.setShown(true);
        QVERIFY(reader.isShown());
        QCOMPARE(changed.count(), 2);
    }

    void newTabs()
    {
        Setup setup;
        QCOMPARE(setup.title(0), u"New tab"_s);
        setup.tabs.add();
        QCOMPARE(setup.tabs.rowCount(), 2);
        QCOMPARE(setup.tabs.activeTab(), setup.idAt(1));
        setup.views.at(setup.first)->open(m_a);
        QCOMPARE(setup.title(0), m_a.toDisplayString());
        QCOMPARE(setup.title(1), u"New tab"_s);
    }

    void choosingTheNext()
    {
        Setup setup;
        setup.tabs.add();
        setup.tabs.add();
        const QList<TabId> ids = setup.ids();
        setup.tabs.chooseNext(1);
        QCOMPARE(setup.tabs.activeTab(), ids[0]);
        setup.tabs.chooseNext(1);
        QCOMPARE(setup.tabs.activeTab(), ids[1]);
        setup.tabs.chooseNext(-1);
        setup.tabs.chooseNext(-1);
        QCOMPARE(setup.tabs.activeTab(), ids[2]);
    }

    void closing()
    {
        Setup setup;
        setup.tabs.add();
        setup.tabs.requestClose(setup.first);
        setup.tabs.requestClose(setup.first);
        QCOMPARE(setup.tabs.rowCount(), 1);
        // An empty one takes the place of the last one, also when that closes itself.
        for (const bool byItself : {false, true}) {
            const TabId last = setup.tabs.activeTab();
            if (byItself)
                emit setup.views.at(last)->closed();
            else
                setup.tabs.requestClose(last);
            QTRY_COMPARE(setup.tabs.rowOf(last), -1);
            QCOMPARE(setup.tabs.rowCount(), 1);
            QCOMPARE(setup.title(0), u"New tab"_s);
        }
    }

    // Pages without an engine have nothing to say.
    void closingTheWindow()
    {
        Setup setup;
        setup.tabs.add();
        setup.tabs.add();
        QSignalSpy mayClose(&setup.tabs, &WindowTabs::mayClose);
        QSignalSpy stayed(&setup.tabs, &WindowTabs::stayed);
        setup.tabs.askToClose();
        QCOMPARE(mayClose.count(), 1);
        QCOMPARE(setup.tabs.rowCount(), 3);
        // Asked anew each time.
        setup.tabs.stay();
        setup.tabs.askToClose();
        QCOMPARE(mayClose.count(), 2);
        QCOMPARE(stayed.count(), 0);
    }

    void tabsThatAsk()
    {
        Setup setup;
        const TabId other = setup.first;
        setup.tabs.add();
        const auto isMarked = [&](TabId tab) {
            return setup.tabs.index(setup.tabs.rowOf(tab)).data(TabListModel::AskingRole).toBool();
        };
        PageDialogs *dialogs = setup.views.at(other)->dialogs();
        dialogs->ask(PageDialogs::Kind::Alert, {}, u"Boo"_s, {}, [](bool, const QString &) { });
        QVERIFY(isMarked(other));
        // It waits there.
        QVERIFY(setup.tabs.activeTab() != other);
        dialogs->accept();
        QVERIFY(!isMarked(other));

        FileRequest *files = setup.views.at(other)->files();
        files->ask(FileRequest::Kind::File, {}, [](const QStringList &) { });
        QVERIFY(isMarked(other));
        files->cancel();
        QVERIFY(!isMarked(other));

        // The kid closes it, so its question has to be seen.
        dialogs->leave(true);
        dialogs->askToLeave(false, [](bool, const QString &) { });
        QCOMPARE(setup.tabs.activeTab(), other);
        dialogs->dismiss();
        QCOMPARE(setup.tabs.rowCount(), 2);
    }

    void linksInNewTabs()
    {
        Setup setup;
        setup.tabs.add();
        setup.tabs.choose(setup.first);
        const TabId last = setup.idAt(1);
        setup.ask(setup.first, {.address = m_a, .byUser = true, .background = true});
        setup.ask(setup.first, {.address = m_b, .byUser = true, .background = true});
        QCOMPARE(setup.tabs.rowCount(), 4);
        QCOMPARE(setup.idAt(3), last);
        QCOMPARE(setup.address(setup.idAt(1)), m_a);
        QCOMPARE(setup.address(setup.idAt(2)), m_b);
        QCOMPARE(setup.tabs.activeTab(), setup.first);

        setup.ask(setup.first, {.address = m_b, .byUser = true});
        QCOMPARE(setup.tabs.activeTab(), setup.idAt(3));
        // A tab in the background doesn't take the kid away.
        setup.ask(setup.first, {.address = m_b, .byUser = true});
        QCOMPARE(setup.tabs.rowCount(), 6);
        QCOMPARE(setup.tabs.activeTab(), setup.idAt(3));
    }

    void windowsGoBackToTheirOpener()
    {
        Setup setup;
        setup.tabs.add();
        setup.tabs.choose(setup.first);
        setup.ask(setup.first, {.address = m_a, .byUser = true, .sized = true});
        const TabId window = setup.tabs.activeTab();
        QCOMPARE(window, setup.idAt(1));
        setup.tabs.requestClose(window);
        QCOMPARE(setup.tabs.activeTab(), setup.first);
    }

    void blockedPopup()
    {
        Setup setup;
        QSignalSpy changed(&setup.tabs, &WindowTabs::popupBlockedChanged);
        for (int i = 0; i < 100; ++i)
            setup.ask(setup.first, {.address = i == 0 ? m_a : m_b});
        QVERIFY(setup.tabs.isPopupBlocked());
        QCOMPARE(changed.count(), 1);
        QCOMPARE(setup.tabs.rowCount(), 1);

        // It belongs to its tab.
        setup.tabs.add();
        QVERIFY(!setup.tabs.isPopupBlocked());
        setup.tabs.openBlockedPopup();
        QCOMPARE(setup.tabs.rowCount(), 2);
        setup.tabs.choose(setup.first);
        QVERIFY(setup.tabs.isPopupBlocked());

        setup.tabs.openBlockedPopup();
        QCOMPARE(setup.tabs.activeTab(), setup.idAt(1));
        QCOMPARE(setup.address(setup.idAt(1)), m_a);
        setup.tabs.choose(setup.first);
        QVERIFY(!setup.tabs.isPopupBlocked());
    }

    void forgettingABlockedPopup()
    {
        Setup setup;
        setup.ask(setup.first, {.address = m_a});
        setup.tabs.dismissBlockedPopup();
        QVERIFY(!setup.tabs.isPopupBlocked());
        QCOMPARE(setup.tabs.rowCount(), 1);
        // The page goes on trying, and nobody hears of it.
        setup.ask(setup.first, {.address = m_a});
        QVERIFY(!setup.tabs.isPopupBlocked());

        // Another page has nothing to do with it.
        emit setup.views.at(setup.first)->arrived();
        setup.ask(setup.first, {.address = m_a});
        QVERIFY(setup.tabs.isPopupBlocked());
        emit setup.views.at(setup.first)->arrived();
        QVERIFY(!setup.tabs.isPopupBlocked());
    }

    void addressesThatAreNotOpened_data()
    {
        QTest::addColumn<QString>("address");
        for (const char *address : {"", "about:blank", "file:///etc/passwd", "chrome://version",
                                    "mailto:a@b.example", "javascript:alert(1)"})
            QTest::newRow(address) << QString::fromLatin1(address);
    }
    void addressesThatAreNotOpened()
    {
        QFETCH(QString, address);
        Setup setup;
        for (const bool byUser : {true, false})
            setup.ask(setup.first, {.address = QUrl(address), .byUser = byUser});
        QCOMPARE(setup.tabs.rowCount(), 1);
        QVERIFY(!setup.tabs.isPopupBlocked());
    }
};

QTEST_MAIN(TestWindowTabs)
#include "tst_windowtabs.moc"
