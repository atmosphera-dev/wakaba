// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fakeprofilebackend.h"
#include "profilelistmodel.h"
#include "testfiles.h"
#include "testpictures.h"

#include <QAbstractItemModelTester>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

using State = ProfileSession::State;
using Reason = ProfileSession::LockReason;
using LockProgress = ProfileSession::LockProgress;

class TestProfileListModel : public QObject
{
    Q_OBJECT

private:
    // A model that is checked for consistency on every change.
    struct Setup
    {
        QTemporaryDir directory;
        FakeProfileBackend backend;
        ProfileRegistry registry{directory.path()};
        ProfileSessions sessions{registry, backend};
        ProfileListModel model{sessions};
        QAbstractItemModelTester tester{&model,
                                        QAbstractItemModelTester::FailureReportingMode::QtTest};
        QSignalSpy dataChanged{&model, &ProfileListModel::dataChanged};

        QUuid create(const QString &handle)
        {
            QSignalSpy finished(&sessions, &ProfileSessions::createFinished);
            sessions.create(handle, {}, rightPassword());
            backend.answer(true);
            return finished.last().at(1).toUuid();
        }

        QVariant value(int row, int role) const { return model.data(model.index(row), role); }

        QStringList handles() const
        {
            QStringList result;
            for (int row = 0; row < model.rowCount(); ++row)
                result.append(value(row, ProfileListModel::HandleRole).toString());
            return result;
        }

        // The row and the roles of the last change.
        std::pair<int, QList<int>> lastChange() const
        {
            const QVariantList change = dataChanged.last();
            return {change.at(0).toModelIndex().row(), change.at(2).value<QList<int>>()};
        }
    };

private slots:
    void roles()
    {
        const Setup setup;
        const QHash<int, QByteArray> expected{
                {ProfileListModel::ProfileIdRole, "profileId"},
                {ProfileListModel::HandleRole, "handle"},
                {ProfileListModel::PictureRole, "picture"},
                {ProfileListModel::StateRole, "state"},
                {ProfileListModel::LockReasonRole, "lockReason"},
                {ProfileListModel::LockedRole, "locked"},
                {ProfileListModel::LockProgressRole, "lockProgress"},
                {ProfileListModel::IconIdRole, "iconId"},
        };
        QCOMPARE(setup.model.roleNames(), expected);
        QCOMPARE(setup.model.rowCount(), 0);
        QVERIFY(!setup.value(0, ProfileListModel::HandleRole).isValid());
    }

    void showsTheProfiles()
    {
        Setup setup;
        QSignalSpy inserted(&setup.model, &ProfileListModel::rowsInserted);
        const QUuid school = setup.create(u"school"_s);
        const QUuid home = setup.create(u"home"_s);
        QCOMPARE(inserted.count(), 2);
        QCOMPARE(setup.handles(), QStringList({u"school"_s, u"home"_s}));
        QCOMPARE(setup.value(0, ProfileListModel::ProfileIdRole).toUuid(), school);
        QCOMPARE(setup.value(1, ProfileListModel::ProfileIdRole).toUuid(), home);
        QCOMPARE(setup.value(0, ProfileListModel::StateRole).value<State>(), State::Unlocked);
        // QML compares it with a number.
        QCOMPARE(setup.value(0, ProfileListModel::StateRole).toInt(), int(State::Unlocked));

        // Another model starts with them.
        const ProfileListModel second(setup.sessions);
        QCOMPARE(second.rowCount(), 2);
    }

    void followsLockingAndUnlocking()
    {
        Setup setup;
        setup.create(u"school"_s);
        const QUuid home = setup.create(u"home"_s);
        const auto state = [&] {
            return setup.value(1, ProfileListModel::StateRole).value<State>();
        };
        const auto reason = [&] {
            return setup.value(1, ProfileListModel::LockReasonRole).value<Reason>();
        };
        const auto locked = [&] { return setup.value(1, ProfileListModel::LockedRole).toBool(); };
        const auto progress = [&] {
            return LockProgress(setup.value(1, ProfileListModel::LockProgressRole).toInt());
        };
        using Model = ProfileListModel;
        const auto changed = [&](const QList<int> &roles) {
            QCOMPARE(setup.lastChange(), std::pair(1, roles));
        };
        setup.dataChanged.clear();
        QVERIFY(!locked());

        setup.sessions.session(home)->lock(Reason::Idle);
        QCOMPARE(state(), State::Locking);
        QCOMPARE(reason(), Reason::Idle);
        // Nothing of it is shown any more, but it doesn't say that it is locked.
        QVERIFY(locked());
        QCOMPARE(progress(), LockProgress::Working);
        changed({Model::StateRole, Model::LockReasonRole, Model::LockedRole,
                 Model::LockProgressRole});
        setup.backend.answer(false);
        QCOMPARE(progress(), LockProgress::Failed);
        QVERIFY(locked());
        changed({Model::LockProgressRole});
        setup.sessions.session(home)->lock(Reason::Kid);
        QCOMPARE(progress(), LockProgress::Working);
        changed({Model::LockProgressRole});
        setup.backend.answer(true);
        QCOMPARE(state(), State::Locked);
        QCOMPARE(progress(), LockProgress::Done);
        QCOMPARE(reason(), Reason::Idle);
        setup.sessions.session(home)->unlock(rightPassword());
        QCOMPARE(state(), State::Unlocking);
        QVERIFY(locked());
        changed({Model::StateRole});
        setup.backend.answer(true);
        QCOMPARE(state(), State::Unlocked);
        QCOMPARE(reason(), Reason::None);
        QVERIFY(!locked());
        changed({Model::StateRole, Model::LockReasonRole, Model::LockedRole});
    }

    void followsHandleAndPicture()
    {
        Setup setup;
        setup.create(u"school"_s);
        const QUuid id = setup.create(u"home"_s);
        setup.dataChanged.clear();
        const auto picture = [&] { return setup.value(1, ProfileListModel::PictureRole).toUrl(); };

        QCOMPARE(setup.registry.setHandle(id, u"new"_s), RegistryResult::Done);
        QCOMPARE(setup.handles(), QStringList({u"school"_s, u"new"_s}));
        QCOMPARE(setup.lastChange(), std::pair(1, QList<int>({ProfileListModel::HandleRole})));

        QCOMPARE(picture(), ProfileListModel::defaultPicture());
        const QString original = setup.directory.filePath(u"original.png"_s);
        QVERIFY(writeFile(original, encoded(quarters({64, 64}), "PNG")));
        QCOMPARE(setup.registry.setPicture(id, ProfilePicture::fromFile(original)),
                 RegistryResult::Done);
        QCOMPARE(setup.lastChange(), std::pair(1, QList<int>({ProfileListModel::PictureRole})));
        QCOMPARE(QImage(picture().toLocalFile()).size(), QSize(256, 256));

        // Another address, or QML would go on showing the one it has.
        const QUrl first = picture();
        QCOMPARE(setup.registry.setPicture(id, ProfilePicture::fromFile(original)),
                 RegistryResult::Done);
        QVERIFY(picture() != first);
        QCOMPARE(setup.registry.setPicture(id, {}), RegistryResult::Done);
        QCOMPARE(picture(), ProfileListModel::defaultPicture());
        QCOMPARE(setup.dataChanged.count(), 4);
        QCOMPARE(setup.registry.setPicture(id, ProfilePicture::icon(u"bunny"_s)),
                 RegistryResult::Done);
        QCOMPARE(setup.value(1, ProfileListModel::IconIdRole).toString(), u"bunny"_s);
        QCOMPARE(setup.lastChange(), std::pair(1, QList<int>({ProfileListModel::IconIdRole})));
        QCOMPARE(setup.dataChanged.count(), 5);
    }

    void defaultPictureExists()
    {
        const QUrl url = ProfileListModel::defaultPicture();
        QCOMPARE(url.scheme(), u"qrc"_s);
        QCOMPARE(QImage(u':' + url.path()).size(), QSize(256, 256));
    }

    void followsRemoving()
    {
        Setup setup;
        const QUuid first = setup.create(u"first"_s);
        const QUuid second = setup.create(u"second"_s);
        setup.create(u"third"_s);
        setup.sessions.lockAll(Reason::Kid);
        while (setup.backend.waiting())
            setup.backend.answer(true);
        QSignalSpy reset(&setup.model, &ProfileListModel::modelReset);

        QCOMPARE(setup.sessions.remove(second, u"second"_s),
                 ProfileSessions::RemoveResult::Removed);
        setup.backend.answer(true);
        QCOMPARE(setup.handles(), QStringList({u"first"_s, u"third"_s}));
        QCOMPARE(setup.sessions.remove(first, u"first"_s), ProfileSessions::RemoveResult::Removed);
        setup.backend.answer(true);
        QCOMPARE(setup.handles(), QStringList({u"third"_s}));
        QCOMPARE(reset.count(), 0);
    }

    void refusedCreationIsNeverShown()
    {
        Setup setup;
        QSignalSpy inserted(&setup.model, &ProfileListModel::rowsInserted);
        setup.sessions.create(u"school"_s, {}, rightPassword());
        QCOMPARE(setup.model.rowCount(), 0);
        setup.backend.answer(false);
        QCOMPARE(inserted.count(), 0);
    }

    // For example when the file was changed by hand.
    void followsAnotherOrder()
    {
        Setup setup;
        setup.create(u"first"_s);
        const QUuid second = setup.create(u"second"_s);
        setup.create(u"third"_s);
        const QString path = setup.directory.filePath(u"profiles.json"_s);
        QJsonObject json = QJsonDocument::fromJson(readFile(path)).object();
        const QJsonArray before = json["profiles"_L1].toArray();
        json["profiles"_L1] = QJsonArray{before.at(2), before.at(1)};
        QVERIFY(writeFile(path, QJsonDocument(json).toJson()));

        QSignalSpy moved(&setup.model, &ProfileListModel::rowsMoved);
        QCOMPARE(setup.registry.setHandle(second, u"new"_s), RegistryResult::Done);
        QCOMPARE(setup.handles(), QStringList({u"third"_s, u"new"_s}));
        QCOMPARE(moved.count(), 1);
    }
};

QTEST_GUILESS_MAIN(TestProfileListModel)
#include "tst_profilelistmodel.moc"
