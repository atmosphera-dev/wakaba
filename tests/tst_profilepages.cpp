// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profilesettingseditor.h"
#include "siterecordsmodel.h"
#include "browser/profilepagepatience.h"

#include <QSignalSpy>
#include <QTest>
#include <QQmlComponent>
#include <QQmlEngine>

#include <memory>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

struct Records : SiteRecords
{
    void list(const QUuid &id, Listed reply) override
    {
        profile = id;
        listings << reply;
    }
    void details(const QUuid &id, const QString &site, Detailed reply) override
    {
        profile = id;
        detailedSite = site;
        detailsReplies << reply;
    }
    void forget(const QUuid &id, const QString &site, Forgotten reply) override
    {
        profile = id;
        forgottenSite = site;
        deletions << reply;
    }
    void forgetAll(const QUuid &id, Forgotten reply) override { forget(id, {}, reply); }
    QUuid profile;
    QString detailedSite;
    QString forgottenSite;
    QList<Listed> listings;
    QList<Detailed> detailsReplies;
    QList<Forgotten> deletions;
};

struct Settings : ProfileSettingsStore
{
    std::optional<ProfileSettings> settings(const QUuid &) const override { return value; }
    bool setSettings(const QUuid &profile, const ProfileSettings &next) override
    {
        id = profile;
        if (!works)
            return false;
        value = next;
        return true;
    }
    std::optional<ProfileSettings> value{ProfileSettings()};
    QUuid id;
    bool works = true;
};

QList<SiteRecord> sample()
{
    return {{u"alpha.test"_s, QDateTime::fromMSecsSinceEpoch(1'700'000'000'000)},
            {u"beta.test"_s, std::nullopt}};
}

} // namespace

class TestProfilePages : public QObject
{
    Q_OBJECT

private slots:
    void freshProfilePageWaitIsUsedOncePerProfile()
    {
        constexpr int ordinaryPatience = 15'000;
        QSet<QUuid> waited;
        const QUuid first = QUuid::createUuid();
        const QUuid second = QUuid::createUuid();
        QCOMPARE(profilePagePatience(waited, first, ordinaryPatience), 75'000);
        QCOMPARE(profilePagePatience(waited, first, ordinaryPatience), ordinaryPatience);
        QCOMPARE(profilePagePatience(waited, second, ordinaryPatience), 75'000);
        QCOMPARE(profilePagePatience(waited, first, ordinaryPatience), ordinaryPatience);
    }

    void listsAndUpdates()
    {
        Records backend;
        const QUuid id = QUuid::createUuid();
        SiteRecordsModel model(backend, id);
        QVERIFY(model.loading());
        model.refresh();
        QCOMPARE(backend.profile, id);
        backend.listings.takeFirst()(sample());
        QVERIFY(!model.loading());
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(model.index(0).data(SiteRecordsModel::Site), u"alpha.test"_s);
        const auto date = model.index(0).data(SiteRecordsModel::LastVisit).toDateTime();
        QCOMPARE(model.index(0).data(SiteRecordsModel::ForgetDate).toDateTime(), date.addDays(7));
        QVERIFY(!model.index(1).data(SiteRecordsModel::LastVisit).isValid());
        QVERIFY(!model.index(1).data(SiteRecordsModel::ForgetDate).isValid());
        QVERIFY(!model.index(0).data(SiteRecordsModel::VisitedPages).isValid());
        model.choose(u"alpha.test"_s);
        QCOMPARE(backend.detailedSite, u"alpha.test"_s);
        backend.detailsReplies.takeFirst()(SiteRecordDetails{4096, 2, 1});
        QCOMPARE(model.index(0).data(SiteRecordsModel::CookieCount), 3);
        QCOMPARE(model.index(0).data(SiteRecordsModel::StoredSize), 4096);
        QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
        model.refresh();
        auto changed = sample();
        changed[0].lastVisit = date.addSecs(10);
        backend.listings.takeFirst()(changed);
        QCOMPARE(model.chosenSite(), u"alpha.test"_s);
        QCOMPARE(reset.size(), 0);
        QCOMPARE(model.index(0).data(SiteRecordsModel::LastVisit).toDateTime(), date.addSecs(10));
        model.refresh();
        backend.listings.takeFirst()(QList<SiteRecord>{sample().last()});
        QCOMPARE(model.rowCount(), 1);
        QVERIFY(model.chosenSite().isEmpty());
        // A late details answer cannot reintroduce the decayed record.
        backend.detailsReplies.takeFirst()(SiteRecordDetails{99, 9, 9});
        QCOMPARE(model.rowCount(), 1);
    }

    void unknownDetailsAndReadFailure()
    {
        Records backend;
        SiteRecordsModel model(backend, QUuid::createUuid());
        model.refresh();
        backend.listings.takeFirst()(std::nullopt);
        QVERIFY(!model.loading());
        QVERIFY(!model.problem().isEmpty());
        model.refresh();
        backend.listings.takeFirst()(sample());
        QVERIFY(model.problem().isEmpty());
        model.choose(u"alpha.test"_s);
        backend.detailsReplies.takeFirst()(SiteRecordDetails{100, -1, 2});
        QVERIFY(!model.index(0).data(SiteRecordsModel::CookieCount).isValid());
        model.refresh();
        backend.listings.takeFirst()(sample());
        backend.detailsReplies.takeFirst()(std::nullopt);
        QVERIFY(!model.index(0).data(SiteRecordsModel::StoredSize).isValid());
    }

    void latestVisitOrdersRowsWithoutLosingIdentity()
    {
        Records backend;
        SiteRecordsModel model(backend, QUuid::createUuid());
        model.refresh();
        auto records = sample();
        records.append({u"aardvark.test"_s, {}});
        backend.listings.takeFirst()(records);
        QCOMPARE(model.index(0).data(SiteRecordsModel::Site), u"alpha.test"_s);
        QCOMPARE(model.index(1).data(SiteRecordsModel::Site), u"aardvark.test"_s);
        QPersistentModelIndex alpha(model.index(0));
        model.refresh();
        records[1].lastVisit = records[0].lastVisit->addSecs(1);
        backend.listings.takeFirst()(records);
        QCOMPARE(model.index(0).data(SiteRecordsModel::Site), u"beta.test"_s);
        QCOMPARE(alpha.row(), 1);
        QCOMPARE(alpha.data(SiteRecordsModel::Site), u"alpha.test"_s);
    }

    void cataloguePollingDoesNotSupersedeSlowDetails()
    {
        Records backend;
        SiteRecordsModel model(backend, QUuid::createUuid());
        model.refresh();
        backend.listings.takeFirst()(sample());
        model.choose(u"alpha.test"_s);
        QCOMPARE(backend.detailsReplies.size(), 1);
        model.refresh();
        backend.listings.takeFirst()(sample());
        // A later timer tick must not obsolete the still-pending size/count query.
        QCOMPARE(backend.detailsReplies.size(), 1);
        backend.detailsReplies.takeFirst()(SiteRecordDetails{321, 2, 1});
        QCOMPARE(model.index(0).data(SiteRecordsModel::StoredSize), 321);
        model.refresh();
        backend.listings.takeFirst()(sample());
        QCOMPARE(backend.detailsReplies.size(), 1);
    }

    void detailsFollowTheChosenSite()
    {
        Records backend;
        SiteRecordsModel model(backend, QUuid::createUuid());
        model.setActive(true);
        backend.listings.takeFirst()(sample());
        model.setActive(false);
        QVERIFY(!model.active());
        model.choose(u"alpha.test"_s);
        model.choose(u"beta.test"_s);
        backend.detailsReplies.takeFirst()(SiteRecordDetails{100, 2, 1});
        QVERIFY(!model.index(0).data(SiteRecordsModel::CookieCount).isValid());
        backend.detailsReplies.takeFirst()(SiteRecordDetails{200, 1, 0});
        QCOMPARE(model.index(1).data(SiteRecordsModel::CookieCount), 1);
        QCOMPARE(model.index(1).data(SiteRecordsModel::StoredSize), 200);
    }

    void deletion_data()
    {
        QTest::addColumn<bool>("all");
        QTest::addColumn<bool>("ok");
        for (bool all : {false, true})
            for (bool ok : {false, true})
                QTest::newRow(qPrintable(QString::number(all) + QString::number(ok))) << all << ok;
    }
    void deletion()
    {
        QFETCH(bool, all);
        QFETCH(bool, ok);
        Records backend;
        SiteRecordsModel model(backend, QUuid::createUuid());
        model.refresh();
        backend.listings.takeFirst()(sample());
        model.refresh(); // Overtaken catalogue must not remove the pending row.
        if (all)
            model.forgetAll();
        else
            model.forget(u"alpha.test"_s);
        QCOMPARE(model.progress(), 1);
        QCOMPARE(model.forgettingAll(), all);
        QCOMPARE(model.forgettingSites(), all ? QStringList() : QStringList({u"alpha.test"_s}));
        backend.listings.takeFirst()(QList<SiteRecord>{});
        QCOMPARE(model.rowCount(), 2);
        // Once more changes nothing.
        if (all)
            model.forgetAll();
        else
            model.forget(u"alpha.test"_s);
        QCOMPARE(backend.deletions.size(), 1);
        backend.deletions.takeFirst()(ok);
        QCOMPARE(model.rowCount(), ok ? (all ? 0 : 1) : 2);
        QCOMPARE(model.progress(), ok ? 0 : 2);
    }

    void severalAreForgottenInTurn()
    {
        Records backend;
        SiteRecordsModel model(backend, QUuid::createUuid());
        model.refresh();
        backend.listings.takeFirst()(sample());
        model.forget(u"alpha.test"_s);
        model.forget(u"alpha.test"_s);
        model.forget(u"beta.test"_s);
        model.forget(u"beta.test"_s);
        QCOMPARE(backend.deletions.size(), 1);
        QCOMPARE(model.forgettingSites(), QStringList({u"alpha.test"_s, u"beta.test"_s}));
        // The kid is at the next one by now, so this has to be said elsewhere.
        model.choose(u"beta.test"_s);
        backend.deletions.takeFirst()(false);
        QVERIFY(!model.problem().isEmpty());
        QCOMPARE(backend.forgottenSite, u"beta.test"_s);
        QCOMPARE(model.progress(), 1);
        QCOMPARE(model.forgettingSites(), QStringList({u"beta.test"_s}));
        QCOMPARE(model.rowCount(), 2);
        backend.deletions.takeFirst()(true);
        QCOMPARE(model.progress(), 0);
        QCOMPARE(model.rowCount(), 1);
        QCOMPARE(model.index(0).data(SiteRecordsModel::Site), u"alpha.test"_s);
        QVERIFY(model.forgettingSites().isEmpty());
    }

    void allAreForgottenAfterTheOneInWork()
    {
        Records backend;
        SiteRecordsModel model(backend, QUuid::createUuid());
        model.refresh();
        backend.listings.takeFirst()(sample());
        model.forget(u"alpha.test"_s);
        model.forgetAll();
        QVERIFY(model.forgettingAll());
        QCOMPARE(backend.deletions.size(), 1);
        backend.deletions.takeFirst()(true);
        QCOMPARE(backend.forgottenSite, QString());
        QCOMPARE(backend.deletions.size(), 1);
        backend.deletions.takeFirst()(true);
        QCOMPARE(model.rowCount(), 0);
        QVERIFY(!model.forgettingAll());
        QCOMPARE(model.progress(), 0);
    }

    void rowsStayWhileTheyAreHeld()
    {
        Records backend;
        SiteRecordsModel model(backend, QUuid::createUuid());
        // The first ones come all the same.
        model.setHeld(true);
        model.refresh();
        backend.listings.takeFirst()(sample());
        QCOMPARE(model.rowCount(), 2);
        model.setHeld(false);
        // On its way when they are held.
        QCOMPARE(backend.listings.size(), 1);
        model.setHeld(true);
        backend.listings.takeFirst()(QList<SiteRecord>{});
        QCOMPARE(model.rowCount(), 2);
        model.refresh();
        QVERIFY(backend.listings.isEmpty());

        QSignalSpy moved(&model, &QAbstractItemModel::rowsMoved);
        QSignalSpy removed(&model, &QAbstractItemModel::rowsRemoved);
        model.forget(u"alpha.test"_s);
        backend.deletions.takeFirst()(true);
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(model.progress(), 0);
        QCOMPARE(model.forgettingSites(), QStringList({u"alpha.test"_s}));
        // Not once more.
        model.forget(u"alpha.test"_s);
        QVERIFY(backend.deletions.isEmpty());
        QVERIFY(moved.isEmpty() && removed.isEmpty());

        model.setHeld(false);
        QCOMPARE(model.rowCount(), 1);
        QVERIFY(model.forgettingSites().isEmpty());
        QCOMPARE(backend.listings.size(), 1);

        // Nothing is left to click on.
        model.setHeld(true);
        model.forgetAll();
        backend.deletions.takeFirst()(true);
        QCOMPARE(model.rowCount(), 0);
    }

    void retireClearsAndRejectsLateAnswers()
    {
        Records backend;
        SiteRecordsModel model(backend, QUuid::createUuid());
        model.setActive(true);
        backend.listings.takeFirst()(sample());
        model.choose(u"alpha.test"_s);
        model.forget(u"alpha.test"_s);
        model.retire();
        QVERIFY(!model.active());
        QCOMPARE(model.rowCount(), 0);
        backend.detailsReplies.takeFirst()(SiteRecordDetails{9, 9, 9});
        backend.deletions.takeFirst()(true);
        model.refresh();
        model.setActive(true);
        model.forgetAll();
        QCOMPARE(model.rowCount(), 0);
        QVERIFY(backend.listings.isEmpty());
        QVERIFY(backend.deletions.isEmpty());
        QVERIFY(!model.active());
    }

    void destroyedModelIgnoresAnswers()
    {
        Records backend;
        {
            SiteRecordsModel model(backend, QUuid::createUuid());
            model.refresh();
        }
        backend.listings.takeFirst()(sample());
    }

    void replacingThePageInputDoesNotTransferAConfirmation()
    {
        Records firstBackend;
        Records secondBackend;
        SiteRecordsModel first(firstBackend, QUuid::createUuid());
        SiteRecordsModel second(secondBackend, QUuid::createUuid());
        first.refresh();
        second.refresh();
        firstBackend.listings.takeFirst()(sample());
        secondBackend.listings.takeFirst()(sample());
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData("import QtQuick; import Wakaba.Window; "
                          "ProfileRecordsPage { width: 900; height: 600; handle: 'school' }",
                          QUrl());
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        const std::unique_ptr<QObject> page(component.createWithInitialProperties(
                {{u"controller"_s, QVariant::fromValue(&first)}}));
        QVERIFY(page);
        QCoreApplication::processEvents();
        QVERIFY(QMetaObject::invokeMethod(page.get(), "ask", Q_ARG(QString, u"alpha.test"_s)));
        QCOMPARE(page->property("question").toInt(), 1);
        QVERIFY(page->setProperty("controller", QVariant::fromValue(&second)));
        QCoreApplication::processEvents();
        QCOMPARE(page->property("question").toInt(), 0);
        QCOMPARE(page->property("chosenSite").toString(), QString());
        QVERIFY(!first.active());
        QVERIFY(second.active());
        QVERIFY(firstBackend.deletions.isEmpty());
        QVERIFY(secondBackend.deletions.isEmpty());
    }

    void settingsPageStopsUsingAnInputThatWasRemoved()
    {
        Settings store;
        ProfileSettingsEditor editor(store, QUuid::createUuid());
        editor.setLockMinutes(30);
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData("import QtQuick; import Wakaba.Window; "
                          "ProfileSettingsPage { width: 900; height: 600; handle: 'school' }",
                          QUrl());
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        const std::unique_ptr<QObject> page(component.createWithInitialProperties(
                {{u"controller"_s, QVariant::fromValue(&editor)}}));
        QVERIFY(page);
        QCOMPARE(page->property("lockMinutes").toInt(), 30);
        QVERIFY(page->property("showComputerLock").toBool());
        QVERIFY(page->property("lockWithComputer").toBool());
        QVERIFY(QMetaObject::invokeMethod(page.get(), "lockWithComputerRequested",
                                          Q_ARG(bool, false)));
        QVERIFY(!editor.lockWithComputer());
        QVERIFY(!page->property("lockWithComputer").toBool());
        QVERIFY(page->setProperty(
                "controller", QVariant::fromValue(static_cast<ProfileSettingsEditor *>(nullptr))));
        QVERIFY(!page->property("enabled").toBool());
        QVERIFY(QMetaObject::invokeMethod(page.get(), "lockWithComputerRequested",
                                          Q_ARG(bool, true)));
        QVERIFY(!store.value->autoLock.withComputer);
        QVERIFY(QMetaObject::invokeMethod(page.get(), "popupNoticeRequested", Q_ARG(bool, false)));
        QVERIFY(store.value->popupNotice);
        Settings otherStore;
        ProfileSettingsEditor other(otherStore, QUuid::createUuid());
        QVERIFY(page->setProperty("controller", QVariant::fromValue(&other)));
        QVERIFY(page->property("enabled").toBool());
        QCOMPARE(page->property("lockMinutes").toInt(), 15);
        QVERIFY(page->property("lockWithComputer").toBool());
        QCOMPARE(editor.lockMinutes(), 30);
    }

    void computerLockIsSavedIndependentlyOfNever()
    {
        Settings store;
        const QUuid id = QUuid::createUuid();
        ProfileSettingsEditor editor(store, id);
        QVERIFY(editor.lockWithComputer());
        editor.setLockWithComputer(false);
        QCOMPARE(store.id, id);
        QVERIFY(!store.value->autoLock.withComputer);
        editor.setLockMinutes(0);
        QVERIFY(!editor.lockWithComputer());
        ProfileSettingsEditor fresh(store, id);
        QVERIFY(!fresh.lockWithComputer());
        QCOMPARE(fresh.lockMinutes(), 0);
        fresh.setLockWithComputer(true);
        QCOMPARE(fresh.lockMinutes(), 0);
        QVERIFY(store.value->autoLock.withComputer);
        store.works = false;
        fresh.setLockWithComputer(false);
        QVERIFY(fresh.lockWithComputer());
        QVERIFY(!fresh.lockProblem().isEmpty());
        store.works = true;
        fresh.setLockWithComputer(false);
        QVERIFY(fresh.lockProblem().isEmpty());
        fresh.retire();
        fresh.setLockWithComputer(true);
        QVERIFY(!store.value->autoLock.withComputer);
    }

    void settingsApplyAndReportFailure()
    {
        Settings store;
        const QUuid id = QUuid::createUuid();
        ProfileSettingsEditor editor(store, id);
        QVERIFY(editor.available());
        QCOMPARE(editor.lockChoices(), QList<int>({1, 2, 5, 10, 15, 30, 60, 120, 240, 480, 0}));
        editor.setLockMinutes(30);
        editor.setPopupNotice(false);
        QCOMPARE(store.id, id);
        QCOMPARE(editor.lockMinutes(), 30);
        QVERIFY(!editor.popupNotice());
        store.works = false;
        editor.setLockMinutes(1);
        QCOMPARE(editor.lockMinutes(), 30);
        QVERIFY(!editor.lockProblem().isEmpty());
        editor.setPopupNotice(true);
        QVERIFY(!editor.popupNotice());
        QVERIFY(!editor.popupProblem().isEmpty());
        editor.setLockMinutes(-2);
        QCOMPARE(editor.lockMinutes(), 30);
        store.works = true;
        editor.setLockMinutes(0);
        QVERIFY(editor.lockProblem().isEmpty());
        QVERIFY(!editor.popupProblem().isEmpty());
        editor.setPopupNotice(true);
        QVERIFY(editor.popupProblem().isEmpty());
        editor.retire();
        editor.setPopupNotice(false);
        editor.setLockMinutes(1);
        QVERIFY(!editor.available());
        QCOMPARE(toMinutes(store.value->autoLock.time), 0);
        QVERIFY(store.value->popupNotice);
    }

    void homeDomainsAreAValueOfTheirOwn()
    {
        Settings store;
        ProfileSettingsEditor editor(store, QUuid::createUuid());
        QVERIFY(!editor.homeDomains());
        editor.setHomeDomains(true);
        QVERIFY(editor.homeDomains() && store.value->homeDomains);
        QVERIFY(store.value->popupNotice && store.value->showSource);
        store.works = false;
        editor.setHomeDomains(false);
        QVERIFY(editor.homeDomains());
        QVERIFY(!editor.homeDomainsProblem().isEmpty());
        QVERIFY(editor.popupProblem().isEmpty() && editor.sourceProblem().isEmpty());
        store.works = true;
        editor.retire();
        QVERIFY(!editor.homeDomains() && editor.homeDomainsProblem().isEmpty());
        editor.setHomeDomains(false);
        QVERIFY(store.value->homeDomains);
    }

    void connectorLinesAreAValueOfTheirOwn()
    {
        Settings store;
        ProfileSettingsEditor editor(store, QUuid::createUuid());
        QVERIFY(editor.connectorLines());
        editor.setConnectorLines(false);
        QVERIFY(!editor.connectorLines() && !store.value->connectorLines);
        QVERIFY(store.value->popupNotice && store.value->showSource);
        store.works = false;
        editor.setConnectorLines(true);
        QVERIFY(!editor.connectorLines());
        store.works = true;
        editor.retire();
        editor.setConnectorLines(true);
        QVERIFY(!store.value->connectorLines);
    }

    void sourceSettingIsAValueOfItsOwn()
    {
        Settings store;
        ProfileSettingsEditor editor(store, QUuid::createUuid());
        QVERIFY(editor.showSource());
        editor.setShowSource(false);
        QVERIFY(!editor.showSource());
        QVERIFY(!store.value->showSource);
        QVERIFY(store.value->popupNotice);
        store.works = false;
        editor.setShowSource(true);
        QVERIFY(!editor.showSource());
        QVERIFY(!editor.sourceProblem().isEmpty());
        QVERIFY(editor.popupProblem().isEmpty() && editor.lockProblem().isEmpty());
        store.works = true;
        editor.setShowSource(true);
        QVERIFY(editor.sourceProblem().isEmpty());
        editor.retire();
        editor.setShowSource(false);
        QVERIFY(store.value->showSource);
    }

    void sitesAreAddedAndMoved()
    {
        Settings store;
        ProfileSettingsEditor editor(store, QUuid::createUuid());
        const auto preview = [&](const QString &text, bool allowing) {
            return editor.previewSite(text, allowing);
        };
        QCOMPARE(preview(u"https://WWW.B\u00fccher.de:8080/a?b"_s, true),
                 QVariantMap({{u"site"_s, u"www.b\u00fccher.de"_s}}));
        QCOMPARE(preview(u"math homework"_s, true),
                 QVariantMap({{u"problem"_s, u"That is not a site. Try classroom.google.com."_s}}));
        QVERIFY(!editor.addSite(u"math homework"_s, true));
        const QVariantMap wholeAddress{
                {u"problem"_s, u"Type the whole address, like classroom.google.com."_s}};
        for (const QString &part : {u"google"_s, u"com"_s, u"github.io"_s}) {
            for (const bool allowing : {true, false}) {
                QCOMPARE(preview(part, allowing), wholeAddress);
                QVERIFY(!editor.addSite(part, allowing));
            }
        }
        QVERIFY(store.id.isNull());

        QVERIFY(editor.addSite(u"b\u00fccher.de"_s, true));
        QCOMPARE(store.value->sites.allowed, QStringList({u"xn--bcher-kva.de"_s}));
        QCOMPARE(editor.allowedSites(), QStringList({u"b\u00fccher.de"_s}));
        QCOMPARE(preview(u"B\u00dcCHER.de"_s, true).value(u"problem"_s),
                 u"b\u00fccher.de is on the list already."_s);
        QCOMPARE(preview(u"b\u00fccher.de"_s, false).value(u"site"_s), u"b\u00fccher.de"_s);
        QVERIFY(editor.addSite(u"b\u00fccher.de"_s, false));
        QCOMPARE(editor.allowedSites(), QStringList());
        QCOMPARE(editor.blockedSites(), QStringList({u"b\u00fccher.de"_s}));
        QCOMPARE(preview(u"b\u00fccher.de"_s, false).value(u"problem"_s),
                 u"b\u00fccher.de is blocked already."_s);
        // The other settings are as before.
        QCOMPARE(editor.lockMinutes(), 15);
    }

    void removedSiteCanBePutBack()
    {
        Settings store;
        const QString one = u"one.example"_s;
        const QString two = u"b\u00fccher.de"_s;
        const QString three = u"three.example"_s;
        ProfileSettingsEditor editor(store, QUuid::createUuid());
        for (const QString &site : {one, two, three})
            QVERIFY(editor.addSite(site, true));
        editor.removeSite(u"unknown.example"_s, true);
        editor.removeSite(two, false);
        QCOMPARE(editor.allowedSites(), QStringList({one, two, three}));
        QCOMPARE(editor.removedSite(), QString());

        editor.removeSite(two, true);
        QCOMPARE(editor.allowedSites(), QStringList({one, three}));
        QCOMPARE(editor.removedSite(), two);
        QVERIFY(editor.removedFromAllowed());
        editor.putBackSite();
        QCOMPARE(editor.allowedSites(), QStringList({one, two, three}));
        QCOMPARE(editor.removedSite(), QString());
        editor.putBackSite();
        QCOMPARE(editor.allowedSites(), QStringList({one, two, three}));

        // Added by hand meanwhile, so there is nothing to put back.
        editor.removeSite(two, true);
        QVERIFY(editor.addSite(two, false));
        QCOMPARE(editor.removedSite(), QString());
        editor.removeSite(two, false);
        QVERIFY(!editor.removedFromAllowed());
        editor.putBackSite();
        QCOMPARE(editor.blockedSites(), QStringList({two}));

        // The list has become shorter than it was.
        editor.removeSite(three, true);
        store.value->sites.allowed.clear();
        editor.reload();
        QCOMPARE(editor.allowedSites(), QStringList());
        editor.putBackSite();
        QCOMPARE(editor.allowedSites(), QStringList({three}));
        editor.removeSite(three, true);
        QCOMPARE(editor.removedSite(), three);
        editor.retire();
        QCOMPARE(editor.removedSite(), QString());
        QCOMPARE(editor.allowedSites(), QStringList());
    }

    // From before that was refused.
    void singleWordCanBeRemovedAndPutBack()
    {
        Settings store;
        store.value->sites.allow(u"google"_s);
        ProfileSettingsEditor editor(store, QUuid::createUuid());
        QCOMPARE(editor.allowedSites(), QStringList({u"google"_s}));
        QVERIFY(editor.addSite(u"google.com"_s, true));
        editor.removeSite(u"google"_s, true);
        QCOMPARE(editor.allowedSites(), QStringList({u"google.com"_s}));
        editor.putBackSite();
        QCOMPARE(editor.allowedSites(), QStringList({u"google"_s, u"google.com"_s}));
    }

    void sitesThatCannotBeSaved()
    {
        Settings store;
        const QString site = u"one.example"_s;
        ProfileSettingsEditor editor(store, QUuid::createUuid());
        QVERIFY(editor.addSite(site, true));
        store.works = false;
        QVERIFY(!editor.addSite(u"two.example"_s, true));
        const QString problem = u"This list could not be saved. Try again."_s;
        QCOMPARE(editor.sitesProblem(), problem);
        editor.removeSite(site, true);
        QCOMPARE(editor.allowedSites(), QStringList({site}));
        QCOMPARE(editor.removedSite(), QString());
        store.works = true;
        editor.removeSite(site, true);
        QCOMPARE(editor.sitesProblem(), QString());
        store.works = false;
        editor.putBackSite();
        // To try again.
        QCOMPARE(editor.removedSite(), site);
        QCOMPARE(editor.sitesProblem(), problem);
    }

    void unreadableSitesAreLeftAlone()
    {
        Settings store;
        const SiteLists later{.unreadable = u"from a later Wakaba"_s};
        store.value->sites = later;
        ProfileSettingsEditor editor(store, QUuid::createUuid());
        QVERIFY(!editor.sitesProblem().isEmpty());
        QCOMPARE(editor.sitesSentence(u"school"_s, {}, {}),
                 u"No site opens in school until Wakaba can read its lists."_s);
        QVERIFY(!editor.addSite(u"one.example"_s, true));
        QVERIFY(!editor.sitesProblem().isEmpty());
        // Other settings can be changed.
        editor.setLockMinutes(30);
        QCOMPARE(editor.lockMinutes(), 30);
        QCOMPARE(store.value->sites, later);
    }

    // Its lists are empty then, and that is not to be taken for lists without a site.
    void lockedProfileSaysNothing_data()
    {
        QTest::addColumn<bool>("retired");
        QTest::newRow("the profile is gone") << false;
        QTest::newRow("nobody uses it any more") << true;
    }
    void lockedProfileSaysNothing()
    {
        QFETCH(bool, retired);
        Settings store;
        store.value->sites.allow(u"one.example"_s);
        ProfileSettingsEditor editor(store, QUuid::createUuid());
        QVERIFY(!editor.sitesSentence(u"school"_s, editor.allowedSites(), {}).isEmpty());
        QCOMPARE(editor.previewSite(u"two.example"_s, true).value(u"site"_s), u"two.example"_s);
        if (retired) {
            editor.retire();
        } else {
            store.value.reset();
            editor.reload();
        }
        QCOMPARE(editor.sitesSentence(u"school"_s, {}, {}), QString());
        QVERIFY(editor.previewSite(u"two.example"_s, true).isEmpty());
        QCOMPARE(editor.sitesProblem(), QString());
    }

    void sitesSentence_data()
    {
        QTest::addColumn<int>("allowed");
        QTest::addColumn<int>("blocked");
        QTest::addColumn<QString>("sentence");
        QTest::newRow("none") << 0 << 0 << u"Any site can open in school."_s;
        QTest::newRow("blocked") << 0 << 1
                                 << u"Any site can open in school except the blocked sites."_s;
        QTest::newRow("one") << 1 << 0
                             << u"Only this site opens in school. Everything else stays closed."_s;
        const QString several =
                u"Only these %1 sites open in school. Everything else stays closed."_s;
        QTest::newRow("two") << 2 << 3 << several.arg(u"two");
        QTest::newRow("nine") << 9 << 0 << several.arg(u"nine");
        QTest::newRow("ten") << 10 << 0 << several.arg(10);
    }
    void sitesSentence()
    {
        QFETCH(int, allowed);
        QFETCH(int, blocked);
        Settings store;
        const ProfileSettingsEditor editor(store, QUuid::createUuid());
        QTEST(editor.sitesSentence(u"school"_s, QStringList(allowed, u"a"_s),
                                   QStringList(blocked, u"b"_s)),
              "sentence");
    }

    void settingsPageShowsTheSitesOfItsProfile()
    {
        Settings store;
        ProfileSettingsEditor editor(store, QUuid::createUuid());
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData("import QtQuick; import Wakaba.Window; "
                          "ProfileSettingsPage { width: 900; height: 600; handle: 'school' }",
                          QUrl());
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        const std::unique_ptr<QObject> page(component.createWithInitialProperties(
                {{u"controller"_s, QVariant::fromValue(&editor)}}));
        QVERIFY(page);
        const auto lists = [&]() -> QObject * {
            for (QObject *child : page->findChildren<QObject *>()) {
                if (child->property("removedFromAllowed").isValid())
                    return child;
            }
            return nullptr;
        };
        QTRY_VERIFY(lists());
        const auto value = [&](const char *name) { return lists()->property(name); };
        QCOMPARE(value("summary").toString(), u"Any site can open in school."_s);

        QVERIFY(editor.addSite(u"one.example"_s, true));
        QCOMPARE(value("allowed").toStringList(), QStringList({u"one.example"_s}));
        QCOMPARE(value("summary").toString(),
                 u"Only this site opens in school. Everything else stays closed."_s);
        QVERIFY(QMetaObject::invokeMethod(lists(), "removeRequested",
                                          Q_ARG(QString, u"one.example"_s), Q_ARG(bool, true)));
        QCOMPARE(store.value->sites.allowed, QStringList());
        QCOMPARE(value("removedSite").toString(), u"one.example"_s);
        QVERIFY(value("removedFromAllowed").toBool());
        QVERIFY(QMetaObject::invokeMethod(lists(), "undoRequested"));
        QCOMPARE(store.value->sites.allowed, QStringList({u"one.example"_s}));
        QCOMPARE(value("removedSite").toString(), QString());

        // Another profile has its own.
        Settings otherStore;
        otherStore.value->sites.block(u"two.example"_s);
        ProfileSettingsEditor other(otherStore, QUuid::createUuid());
        QVERIFY(page->setProperty("controller", QVariant::fromValue(&other)));
        QCOMPARE(value("allowed").toStringList(), QStringList());
        QCOMPARE(value("blocked").toStringList(), QStringList({u"two.example"_s}));
        QVERIFY(page->setProperty(
                "controller", QVariant::fromValue(static_cast<ProfileSettingsEditor *>(nullptr))));
        QCOMPARE(value("blocked").toStringList(), QStringList());
    }

    void unavailableSettingsAreNotEditable()
    {
        Settings store;
        store.value.reset();
        ProfileSettingsEditor editor(store, QUuid::createUuid());
        QVERIFY(!editor.available());
        editor.setLockMinutes(30);
        editor.setLockWithComputer(false);
        QVERIFY(!editor.addSite(u"one.example"_s, true));
        QVERIFY(store.id.isNull());
    }
};

QTEST_MAIN(TestProfilePages)
#include "tst_profilepages.moc"
