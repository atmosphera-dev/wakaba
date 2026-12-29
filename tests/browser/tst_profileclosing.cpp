// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profileclosing.h"

#include "idtext.h"

#include <QSignalSpy>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

const ProfileIdentity first{QUuid::createUuid(), u"1"_s};
const ProfileIdentity second{QUuid::createUuid(), u"4"_s};

void consent(ProfileClosing &closing, const QList<ProfileIdentity> &profiles)
{
    QSignalSpy pages(&closing, &ProfileClosing::pagesRequested);
    QSignalSpy downloads(&closing, &ProfileClosing::downloadsRequested);
    QCoreApplication::processEvents();
    for (qsizetype row = 0; row < profiles.size(); ++row) {
        const auto &profile = profiles.at(row);
        QTRY_COMPARE(closing.phase(), ProfileClosing::Pages);
        closing.pagesReady(idToText(profile.id), profile.generation, closing.round());
        if (row + 1 < profiles.size()) {
            QTRY_VERIFY(!pages.isEmpty()
                        && pages.last().first().toString() == idToText(profiles.at(row + 1).id));
        }
    }
    QTRY_VERIFY(!downloads.isEmpty());
    for (qsizetype row = 0; row < profiles.size(); ++row) {
        const auto &profile = profiles.at(row);
        QTRY_COMPARE(closing.phase(), ProfileClosing::Downloads);
        closing.downloadsReady(idToText(profile.id), profile.generation, closing.round());
        if (row + 1 < profiles.size()) {
            QTRY_VERIFY(downloads.last().first().toString() == idToText(profiles.at(row + 1).id));
        }
    }
    QTRY_COMPARE(closing.phase(), ProfileClosing::Prepared);
}

} // namespace

class TestProfileClosing : public QObject
{
    Q_OBJECT

private slots:
    void cancelledRoundCannotApproveTheSameGeneration()
    {
        ProfileClosing closing;
        QSignalSpy pages(&closing, &ProfileClosing::pagesRequested);
        QVERIFY(closing.request({first}, ProfileClosing::Goal::CloseWindow));
        QTRY_COMPARE(pages.size(), 1);
        const QString oldRound = pages.first().at(2).toString();
        closing.cancel();
        QVERIFY(closing.request({first}, ProfileClosing::Goal::CloseWindow));
        QTRY_COMPARE(pages.size(), 2);
        // Deliver the earlier answer only after the same owner is asked again.
        QVERIFY(oldRound != closing.round());
        closing.pagesReady(idToText(first.id), first.generation, oldRound);
        QCoreApplication::processEvents();
        QCOMPARE(closing.phase(), ProfileClosing::Pages);
        closing.refused(idToText(first.id), first.generation, oldRound);
        QCOMPARE(closing.phase(), ProfileClosing::Pages);
        closing.pagesReady(idToText(first.id), first.generation, closing.round());
        QTRY_COMPARE(closing.phase(), ProfileClosing::Downloads);
        closing.downloadsReady(idToText(first.id), first.generation, oldRound);
        QCoreApplication::processEvents();
        QCOMPARE(closing.phase(), ProfileClosing::Downloads);
        closing.refused(idToText(first.id), first.generation, oldRound);
        QCOMPARE(closing.phase(), ProfileClosing::Downloads);
        closing.downloadsReady(idToText(first.id), first.generation, closing.round());
        QTRY_COMPARE(closing.phase(), ProfileClosing::Prepared);
        closing.refused(idToText(first.id), first.generation, oldRound);
        QCOMPARE(closing.phase(), ProfileClosing::Prepared);
    }

    void earlierOwnerCanWithdrawBeforeCommit_data()
    {
        QTest::addColumn<bool>("prepared");
        QTest::newRow("later owner is asking") << false;
        QTest::newRow("another window is asking") << true;
    }

    void earlierOwnerCanWithdrawBeforeCommit()
    {
        QFETCH(bool, prepared);
        ProfileClosing closing;
        QSignalSpy pages(&closing, &ProfileClosing::pagesRequested);
        QSignalSpy downloads(&closing, &ProfileClosing::downloadsRequested);
        QSignalSpy reset(&closing, &ProfileClosing::resetRequested);
        QSignalSpy locks(&closing, &ProfileClosing::lockRequested);
        QVERIFY(closing.request({first, second}, ProfileClosing::Goal::CloseWindow));
        QTRY_COMPARE(pages.size(), 1);
        closing.pagesReady(idToText(first.id), first.generation, closing.round());
        QTRY_COMPARE(pages.size(), 2);
        closing.pagesReady(idToText(second.id), second.generation, closing.round());
        QTRY_COMPARE(downloads.size(), 1);
        closing.downloadsReady(idToText(first.id), first.generation, closing.round());
        QTRY_COMPARE(downloads.size(), 2);
        if (prepared) {
            closing.downloadsReady(idToText(second.id), second.generation, closing.round());
            QTRY_COMPARE(closing.phase(), ProfileClosing::Prepared);
        }
        // An old unlock generation cannot withdraw this generation's consent.
        closing.refused(idToText(first.id), u"stale"_s, closing.round());
        QCOMPARE(reset.size(), 0);
        closing.refused(idToText(first.id), first.generation, closing.round());
        QCOMPARE(closing.phase(), ProfileClosing::Idle);
        QCOMPARE(reset.size(), 2);
        closing.commit();
        QCOMPARE(locks.size(), 0);
    }

    void committedKidLockCanJoinWindowCompletion()
    {
        ProfileClosing closing;
        QVERIFY(!closing.closeWhenFinished());
        QVERIFY(closing.request({first}, ProfileClosing::Goal::LockProfiles));
        consent(closing, {first});
        closing.commit();
        closing.lockAnswered(first, false);
        QVERIFY(!closing.closingWindow());
        QVERIFY(closing.closeWhenFinished());
        QVERIFY(closing.closingWindow());
        QSignalSpy abandoned(&closing, &ProfileClosing::abandoned);
        closing.abandon();
        QCOMPARE(abandoned.size(), 1);
        QCOMPARE(closing.phase(), ProfileClosing::Unfinished);
    }

    void allConsentThenAllRetirementThenLocks()
    {
        ProfileClosing closing;
        QStringList events;
        connect(&closing, &ProfileClosing::pagesRequested, this,
                [&](const QString &id, const QString &) { events << u"page:"_s + id; });
        connect(&closing, &ProfileClosing::downloadsRequested, this,
                [&](const QString &id, const QString &) { events << u"download:"_s + id; });
        connect(&closing, &ProfileClosing::retirementRequested, this,
                [&](const QString &id, const QString &) { events << u"retire:"_s + id; });
        connect(&closing, &ProfileClosing::lockRequested, this,
                [&](const QString &id, const QString &) { events << u"lock:"_s + id; });
        QVERIFY(closing.request({first, second}, ProfileClosing::Goal::LockProfiles));
        consent(closing, {first, second});
        const QString a = idToText(first.id);
        const QString b = idToText(second.id);
        QCOMPARE(events,
                 QStringList(
                         {u"page:"_s + a, u"page:"_s + b, u"download:"_s + a, u"download:"_s + b}));
        closing.commit();
        QCOMPARE(
                events,
                QStringList({u"page:"_s + a, u"page:"_s + b, u"download:"_s + a, u"download:"_s + b,
                             u"retire:"_s + a, u"retire:"_s + b, u"lock:"_s + a, u"lock:"_s + b}));
        closing.refused(idToText(first.id), first.generation, closing.round());
        QCOMPARE(closing.phase(), ProfileClosing::Locking);
    }

    void refusalResetsEveryEarlierAgreement()
    {
        ProfileClosing closing;
        QSignalSpy reset(&closing, &ProfileClosing::resetRequested);
        QSignalSpy retired(&closing, &ProfileClosing::retirementRequested);
        QSignalSpy locks(&closing, &ProfileClosing::lockRequested);
        QSignalSpy stayed(&closing, &ProfileClosing::stayed);
        QSignalSpy pages(&closing, &ProfileClosing::pagesRequested);
        QVERIFY(closing.request({first, second}, ProfileClosing::Goal::CloseWindow));
        QTRY_COMPARE(pages.size(), 1);
        closing.pagesReady(idToText(first.id), first.generation, closing.round());
        QTRY_COMPARE(pages.size(), 2);
        closing.refused(idToText(second.id), second.generation, closing.round());
        QCOMPARE(closing.phase(), ProfileClosing::Idle);
        QCOMPARE(reset.size(), 2);
        QCOMPARE(stayed.size(), 1);
        QCOMPARE(retired.size(), 0);
        QCOMPARE(locks.size(), 0);
        closing.pagesReady(idToText(second.id), second.generation, closing.round());
        closing.commit();
        QCOMPARE(locks.size(), 0);
    }

    void staleGenerationCannotAdvanceANewRequest()
    {
        ProfileClosing closing;
        QSignalSpy pages(&closing, &ProfileClosing::pagesRequested);
        QVERIFY(closing.request({first}, ProfileClosing::Goal::LockProfiles));
        closing.cancel();
        const ProfileIdentity newer{first.id, u"2"_s};
        QVERIFY(closing.request({newer}, ProfileClosing::Goal::LockProfiles));
        QTRY_COMPARE(pages.size(), 1);
        QCOMPARE(pages.first().at(1).toString(), newer.generation);
        closing.pagesReady(idToText(first.id), first.generation, closing.round());
        QCoreApplication::processEvents();
        QCOMPARE(closing.phase(), ProfileClosing::Pages);
        closing.pagesReady(idToText(newer.id), newer.generation, closing.round());
        QTRY_COMPARE(closing.phase(), ProfileClosing::Downloads);
    }

    void downloadRefusalRollsBackPageAgreements()
    {
        ProfileClosing closing;
        QSignalSpy pages(&closing, &ProfileClosing::pagesRequested);
        QSignalSpy downloads(&closing, &ProfileClosing::downloadsRequested);
        QSignalSpy reset(&closing, &ProfileClosing::resetRequested);
        QSignalSpy locks(&closing, &ProfileClosing::lockRequested);
        QVERIFY(closing.request({first, second}, ProfileClosing::Goal::CloseWindow));
        QTRY_COMPARE(pages.size(), 1);
        closing.pagesReady(idToText(first.id), first.generation, closing.round());
        QTRY_COMPARE(pages.size(), 2);
        closing.pagesReady(idToText(second.id), second.generation, closing.round());
        QTRY_COMPARE(downloads.size(), 1);
        closing.refused(idToText(first.id), first.generation, closing.round());
        QCOMPARE(reset.size(), 2);
        QCOMPARE(locks.size(), 0);
        QCOMPARE(closing.phase(), ProfileClosing::Idle);
    }

    void safetyRetirementNeverWaitsForConsent()
    {
        ProfileClosing closing;
        QSignalSpy pages(&closing, &ProfileClosing::pagesRequested);
        QVERIFY(closing.request({first, second}, ProfileClosing::Goal::CloseWindow));
        QTRY_COMPARE(pages.size(), 1);
        closing.ownerRetired(first);
        closing.refused(idToText(first.id), first.generation, closing.round());
        QCOMPARE(closing.phase(), ProfileClosing::Pages);
        QTRY_COMPARE(pages.size(), 2);
        QCOMPARE(pages.last().first().toString(), idToText(second.id));
        closing.pagesReady(idToText(first.id), first.generation, closing.round());
        consent(closing, {second});
        QSignalSpy locks(&closing, &ProfileClosing::lockRequested);
        QSignalSpy retired(&closing, &ProfileClosing::retirementRequested);
        QSignalSpy finished(&closing, &ProfileClosing::finished);
        closing.commit();
        QCOMPARE(locks.size(), 2);
        QCOMPARE(retired.size(), 1);
        QCOMPARE(retired.first().first().toString(), idToText(second.id));
        closing.lockAnswered(second, true);
        QCOMPARE(finished.size(), 0);
        closing.lockAnswered(first, true);
        QCOMPARE(finished.size(), 1);
    }

    void unfinishedLockIsNotSuccessAndCanFinishLater()
    {
        ProfileClosing closing;
        QSignalSpy finished(&closing, &ProfileClosing::finished);
        QSignalSpy unfinished(&closing, &ProfileClosing::unfinished);
        QVERIFY(closing.request({first, second}, ProfileClosing::Goal::LockProfiles));
        consent(closing, {first, second});
        closing.commit();
        closing.lockAnswered(first, false);
        QCOMPARE(closing.phase(), ProfileClosing::Unfinished);
        QCOMPARE(unfinished.size(), 1);
        QCOMPARE(finished.size(), 0);
        closing.lockAnswered(second, true);
        QCOMPARE(finished.size(), 0);
        QSignalSpy retried(&closing, &ProfileClosing::lockRequested);
        closing.retry();
        QCOMPARE(retried.size(), 1);
        QCOMPARE(retried.first().first().toString(), idToText(first.id));
        closing.lockAnswered({first.id, u"0"_s}, true);
        QCOMPARE(finished.size(), 0);
        closing.lockAnswered(first, true);
        QCOMPARE(finished.size(), 1);
        QCOMPARE(closing.phase(), ProfileClosing::Idle);
    }

    void quitEscapeDoesNotInventALock()
    {
        ProfileClosing closing;
        QSignalSpy abandoned(&closing, &ProfileClosing::abandoned);
        QSignalSpy finished(&closing, &ProfileClosing::finished);
        QVERIFY(closing.request({first}, ProfileClosing::Goal::CloseWindow));
        closing.abandon();
        QCOMPARE(abandoned.size(), 0);
        consent(closing, {first});
        closing.commit();
        closing.abandon();
        QCOMPARE(abandoned.size(), 0);
        closing.lockAnswered(first, false);
        closing.abandon();
        QCOMPARE(abandoned.size(), 1);
        QCOMPARE(closing.phase(), ProfileClosing::Unfinished);
        QCOMPARE(finished.size(), 0);
    }

    void emptyWindowStillUsesPreparation()
    {
        ProfileClosing closing;
        QSignalSpy prepared(&closing, &ProfileClosing::prepared);
        QSignalSpy finished(&closing, &ProfileClosing::finished);
        QVERIFY(closing.request({}, ProfileClosing::Goal::CloseWindow));
        QTRY_COMPARE(prepared.size(), 1);
        QCOMPARE(finished.size(), 0);
        closing.commit();
        QCOMPARE(finished.size(), 1);
    }
};

QTEST_GUILESS_MAIN(TestProfileClosing)
#include "tst_profileclosing.moc"
