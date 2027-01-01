// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "idtext.h"
#include "profileregistry.h"
#include "removeprofile.h"
#include "testfiles.h"
#include "testpictures.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestProfileRegistry : public QObject
{
    Q_OBJECT

private:
    std::optional<QTemporaryDir> m_dir;
    // Does not exist at first.
    QString m_path;

    QString listPath() const { return m_path + u"/profiles.json"_s; }
    QString picturesPath() const { return m_path + u"/pictures"_s; }
    QString foldersPath() const { return m_path + u"/profiles"_s; }

    static QStringList namesIn(const QString &path)
    {
        return QDir(path).entryList(QDir::AllEntries | QDir::Hidden | QDir::System
                                    | QDir::NoDotAndDotDot);
    }

    QJsonObject onDisk() const { return QJsonDocument::fromJson(readFile(listPath())).object(); }

    static QSet<QString> keysOf(const QJsonValue &json)
    {
        const QStringList keys = json.toObject().keys();
        return QSet<QString>(keys.begin(), keys.end());
    }

    // Creates a folder with something in it, as the engine would.
    static QUuid makeFolder(const ProfileRegistry &registry)
    {
        const std::optional<QUuid> id = registry.prepareNew();
        if (!id || !QDir().mkpath(registry.folderOf(*id) + u"/records"_s)
            || !writeFile(registry.folderOf(*id) + u"/records/data"_s, "encrypted")) {
            qFatal("no folder");
        }
        return *id;
    }

    static QUuid add(ProfileRegistry &registry, const QString &handle,
                     const std::optional<ProfilePicture> &picture = {})
    {
        const QUuid id = makeFolder(registry);
        if (registry.add(id, handle, picture) != RegistryResult::Done)
            qFatal("not added");
        return id;
    }

    ProfilePicture picture(const QColor &color) const
    {
        QImage image(32, 32, QImage::Format_RGB32);
        image.fill(color);
        const QString path = m_dir->filePath(u"MyHolidayPhoto.png"_s);
        writeFile(path, encoded(image, "PNG"));
        return ProfilePicture::fromFile(path).value();
    }

    static QStringList handlesOf(const ProfileRegistry &registry)
    {
        QStringList handles;
        for (const Profile &profile : registry.profiles())
            handles.append(profile.handle);
        return handles;
    }

private slots:
    void init()
    {
        m_dir.emplace();
        QVERIFY(m_dir->isValid());
        m_path = m_dir->filePath(u"wakaba"_s);
    }

    void emptyWithoutAFile()
    {
        const ProfileRegistry registry(m_path);
        QCOMPARE(registry.fileStatus(), JsonFileStatus::Missing);
        QVERIFY(registry.profiles().isEmpty());
        QVERIFY(registry.leftovers().isEmpty());
        QVERIFY(!QFileInfo::exists(m_path));
    }

    void profilesSurviveReopening()
    {
        QList<Profile> before;
        {
            ProfileRegistry registry(m_path);
            QSignalSpy changed(&registry, &ProfileRegistry::changed);
            const QUuid school = add(registry, u"  school "_s);
            const QUuid home = add(registry, u"дом 🦊"_s, picture(Qt::red));
            QCOMPARE(changed.count(), 2);

            before = registry.profiles();
            QCOMPARE(before.size(), 2);
            QCOMPARE(before.at(0).id, school);
            QCOMPARE(before.at(0).handle, u"school"_s);
            QCOMPARE(before.at(0).picture, QString());
            QCOMPARE(before.at(0).folder, foldersPath() + u'/' + idToText(school));
            QVERIFY(registry.profile(home) == before.at(1));
            QCOMPARE(QFileInfo(before.at(1).picture).path(), picturesPath());
            QCOMPARE(QImage(before.at(1).picture).size(), QSize(256, 256));
            QVERIFY(!registry.profile(QUuid::createUuid()));
        }
        const ProfileRegistry registry(m_path);
        QCOMPARE(registry.fileStatus(), JsonFileStatus::Ok);
        QVERIFY(registry.profiles() == before);
        QVERIFY(registry.leftovers().isEmpty());
    }

    // The file is not encrypted: anything added here must not say what a profile is
    // used for, or when.
    void writesExactlyTheseKeys()
    {
        ProfileRegistry registry(m_path);
        const QUuid school = add(registry, u"school"_s);
        const QUuid home = add(registry, u"home"_s, picture(Qt::red));

        const QJsonObject json = onDisk();
        QCOMPARE(keysOf(json), QSet<QString>({u"version"_s, u"profiles"_s}));
        const QJsonArray profiles = json["profiles"_L1].toArray();
        QCOMPARE(profiles.size(), 2);
        QCOMPARE(keysOf(profiles.at(0)), QSet<QString>({u"id"_s, u"handle"_s}));
        QCOMPARE(keysOf(profiles.at(1)), QSet<QString>({u"id"_s, u"handle"_s, u"picture"_s}));
        QCOMPARE(profiles.at(0)["id"_L1].toString(), idToText(school));
        QCOMPARE(profiles.at(1)["id"_L1].toString(), idToText(home));

        QCOMPARE(namesIn(m_path), QStringList({u"pictures"_s, u"profiles"_s, u"profiles.json"_s}));
        QCOMPARE(namesIn(picturesPath()),
                 QStringList({profiles.at(1)["picture"_L1].toString() + u".png"_s}));
        QVERIFY(!readFile(listPath()).contains("Holiday"));
    }

    void addNeedsAFolder()
    {
        ProfileRegistry registry(m_path);
        const std::optional<QUuid> id = registry.prepareNew();
        QVERIFY(id);
        QCOMPARE(registry.add(*id, u"a"_s, picture(Qt::red)), RegistryResult::NoFolder);
        QCOMPARE(registry.add(QUuid(), u"a"_s), RegistryResult::NoFolder);

        QVERIFY(writeFile(registry.folderOf(*id), "a file"));
        QCOMPARE(registry.add(*id, u"a"_s), RegistryResult::NoFolder);
        QVERIFY(QFile::remove(registry.folderOf(*id)));

        // A link would lead out of our folder.
        QVERIFY(QDir().mkpath(m_dir->filePath(u"elsewhere"_s)));
        QVERIFY(QFile::link(m_dir->filePath(u"elsewhere"_s), registry.folderOf(*id)));
        QCOMPARE(registry.add(*id, u"a"_s), RegistryResult::NoFolder);

        QVERIFY(!QFile::exists(listPath()));
        QVERIFY(!QFile::exists(picturesPath()));
    }

    void addRefuses()
    {
        ProfileRegistry registry(m_path);
        const QUuid school = add(registry, u"School"_s);
        const QByteArray before = readFile(listPath());
        const QUuid other = makeFolder(registry);
        QSignalSpy changed(&registry, &ProfileRegistry::changed);

        QCOMPARE(registry.add(other, u"a\nb"_s), RegistryResult::InvalidHandle);
        QCOMPARE(registry.add(other, u" sCHOOL"_s, picture(Qt::red)), RegistryResult::HandleTaken);
        QCOMPARE(registry.add(school, u"other"_s), RegistryResult::AlreadyListed);
        QCOMPARE(registry.checkHandle(u"SCHOOL"_s), HandleProblem::Taken);
        QCOMPARE(registry.checkHandle(u" "_s), HandleProblem::Empty);
        QCOMPARE(registry.checkHandle(QString(33, u'a')), HandleProblem::TooLong);
        QCOMPARE(registry.checkHandle(u"a\nb"_s), HandleProblem::Unusable);
        QCOMPARE(registry.checkHandle(u"other"_s), HandleProblem::None);
        QCOMPARE(changed.count(), 0);
        QCOMPARE(readFile(listPath()), before);
        QVERIFY(namesIn(picturesPath()).isEmpty());
    }

    void changesTheHandle()
    {
        ProfileRegistry registry(m_path);
        const QUuid school = add(registry, u"school"_s);
        add(registry, u"home"_s);
        QSignalSpy changed(&registry, &ProfileRegistry::changed);

        QCOMPARE(registry.setHandle(school, u"HOME"_s), RegistryResult::HandleTaken);
        QCOMPARE(registry.setHandle(school, u""_s), RegistryResult::InvalidHandle);
        QCOMPARE(registry.setHandle(QUuid::createUuid(), u"new"_s), RegistryResult::UnknownProfile);
        QCOMPARE(changed.count(), 0);
        // Its own handle isn't taken.
        QCOMPARE(registry.setHandle(school, u"School"_s), RegistryResult::Done);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(handlesOf(ProfileRegistry(m_path)), QStringList({u"School"_s, u"home"_s}));
        QCOMPARE(registry.profiles().first().id, school);
    }

    void iconSurvivesReopening()
    {
        ProfileRegistry registry(m_path);
        const QUuid id = add(registry, u"school"_s);
        QVERIFY(registry.profile(id)->iconId.isEmpty());
        QCOMPARE(registry.setPicture(id, ProfilePicture::icon(u"bunny"_s)), RegistryResult::Done);
        const auto reopened = ProfileRegistry(m_path).profile(id);
        QVERIFY(reopened);
        QCOMPARE(reopened->iconId, u"bunny"_s);
        QVERIFY(reopened->picture.isEmpty());
        QCOMPARE(registry.setPicture(id, picture(Qt::blue)), RegistryResult::Done);
        QVERIFY(ProfileRegistry(m_path).profile(id)->iconId.isEmpty());
    }

    void colorSurvivesReopening()
    {
        ProfileRegistry registry(m_path);
        const QUuid id = add(registry, u"school"_s);
        QVERIFY(registry.profile(id)->colorId.isEmpty());
        // Nothing says that none was picked.
        QCOMPARE(keysOf(onDisk().value(u"profiles"_s)[0]), QSet<QString>({u"id"_s, u"handle"_s}));
        QSignalSpy changed(&registry, &ProfileRegistry::changed);
        QCOMPARE(registry.setColor(id, u"mint"_s), RegistryResult::Done);
        QCOMPARE(changed.size(), 1);
        QCOMPARE(ProfileRegistry(m_path).profile(id)->colorId, u"mint"_s);
        // It is no part of the picture or the handle.
        QCOMPARE(registry.setPicture(id, ProfilePicture::icon(u"bunny"_s)), RegistryResult::Done);
        QCOMPARE(registry.setHandle(id, u"home"_s), RegistryResult::Done);
        QCOMPARE(registry.setPicture(id, std::nullopt), RegistryResult::Done);
        QCOMPARE(ProfileRegistry(m_path).profile(id)->colorId, u"mint"_s);
        QCOMPARE(registry.setColor(id, {}), RegistryResult::Done);
        QCOMPARE(keysOf(onDisk().value(u"profiles"_s)[0]), QSet<QString>({u"id"_s, u"handle"_s}));
        QCOMPARE(registry.setColor(QUuid::createUuid(), u"mint"_s), RegistryResult::UnknownProfile);
    }

    void newProfileWithAColor()
    {
        ProfileRegistry registry(m_path);
        const QUuid id = makeFolder(registry);
        QCOMPARE(registry.add(id, u"school"_s, {}, u"rose"_s), RegistryResult::Done);
        QCOMPARE(ProfileRegistry(m_path).profile(id)->colorId, u"rose"_s);
    }

    // One from a later Wakaba is not lost by using this one, and no odd one costs the list.
    void oddColors()
    {
        ProfileRegistry registry(m_path);
        const QUuid school = add(registry, u"school"_s);
        const QUuid home = add(registry, u"home"_s);
        QJsonObject content = onDisk();
        QJsonArray profiles = content.value(u"profiles"_s).toArray();
        QJsonObject first = profiles.at(0).toObject();
        QJsonObject second = profiles.at(1).toObject();
        first.insert(u"color"_s, u"plaid"_s);
        second.insert(u"color"_s, 7);
        content.insert(u"profiles"_s, QJsonArray{first, second});
        QVERIFY(writeFile(listPath(), QJsonDocument(content).toJson()));
        ProfileRegistry reopened(m_path);
        QCOMPARE(reopened.fileStatus(), JsonFileStatus::Ok);
        QCOMPARE(reopened.profile(school)->colorId, u"plaid"_s);
        QCOMPARE(reopened.profile(home)->colorId, QString());
        QCOMPARE(reopened.setHandle(home, u"house"_s), RegistryResult::Done);
        QCOMPARE(ProfileRegistry(m_path).profile(school)->colorId, u"plaid"_s);
    }

    void changesThePicture()
    {
        ProfileRegistry registry(m_path);
        const QUuid id = add(registry, u"school"_s);
        QSignalSpy changed(&registry, &ProfileRegistry::changed);

        QCOMPARE(registry.setPicture(id, picture(Qt::red)), RegistryResult::Done);
        const QString red = registry.profile(id)->picture;
        QCOMPARE(QImage(red).pixelColor(5, 5), QColor(Qt::red));

        // Another path, so that nobody shows the old picture from a cache.
        QCOMPARE(registry.setPicture(id, picture(Qt::blue)), RegistryResult::Done);
        const QString blue = registry.profile(id)->picture;
        QVERIFY(blue != red);
        QCOMPARE(QImage(blue).pixelColor(5, 5), QColor(Qt::blue));
        QCOMPARE(namesIn(picturesPath()).size(), 1);

        QCOMPARE(registry.setPicture(id, {}), RegistryResult::Done);
        QCOMPARE(registry.profile(id)->picture, QString());
        QVERIFY(namesIn(picturesPath()).isEmpty());
        QCOMPARE(changed.count(), 3);

        QCOMPARE(registry.setPicture(QUuid::createUuid(), picture(Qt::red)),
                 RegistryResult::UnknownProfile);
        QVERIFY(namesIn(picturesPath()).isEmpty());
    }

    void lostPictureGivesTheDefault()
    {
        ProfileRegistry registry(m_path);
        const QUuid id = add(registry, u"school"_s, picture(Qt::red));
        QVERIFY(QFile::remove(registry.profile(id)->picture));
        QCOMPARE(registry.profile(id)->picture, QString());
        QCOMPARE(registry.setPicture(id, picture(Qt::blue)), RegistryResult::Done);
        QVERIFY(!registry.profile(id)->picture.isEmpty());
    }

    void removesEverythingOfAProfile()
    {
        ProfileRegistry registry(m_path);
        const QUuid school = add(registry, u"school"_s, picture(Qt::red));
        const QUuid home = add(registry, u"home"_s, picture(Qt::blue));
        const QString homePicture = registry.profile(home)->picture;
        QSignalSpy changed(&registry, &ProfileRegistry::changed);

        QCOMPARE(removeProfile(registry, school), RegistryResult::Done);
        QVERIFY(!changed.isEmpty());
        QCOMPARE(handlesOf(registry), QStringList(u"home"_s));
        QCOMPARE(namesIn(foldersPath()), QStringList(idToText(home)));
        QCOMPARE(namesIn(picturesPath()), QStringList(QFileInfo(homePicture).fileName()));
        QVERIFY(!readFile(listPath()).contains("school"));
        QCOMPARE(removeProfile(registry, school), RegistryResult::UnknownProfile);
        // The handle is free again.
        QCOMPARE(registry.checkHandle(u"school"_s), HandleProblem::None);
    }

    void removingDoesNotFollowLinks()
    {
        ProfileRegistry registry(m_path);
        const QUuid id = add(registry, u"school"_s);
        const QString outside = m_dir->filePath(u"outside"_s);
        QVERIFY(QDir().mkpath(outside));
        QVERIFY(writeFile(outside + u"/precious"_s, "data"));

        // Inside the folder, and in place of it.
        QVERIFY(QFile::link(outside, registry.folderOf(id) + u"/link"_s));
        QCOMPARE(removeProfile(registry, id), RegistryResult::Done);
        QCOMPARE(readFile(outside + u"/precious"_s), QByteArray("data"));

        const QUuid replaced = add(registry, u"school"_s);
        QVERIFY(QDir(registry.folderOf(replaced)).removeRecursively());
        QVERIFY(QFile::link(outside, registry.folderOf(replaced)));
        QCOMPARE(removeProfile(registry, replaced), RegistryResult::Done);
        QCOMPARE(readFile(outside + u"/precious"_s), QByteArray("data"));
        QVERIFY(namesIn(foldersPath()).isEmpty());
    }

    void removingWithoutAFolder()
    {
        ProfileRegistry registry(m_path);
        const QUuid id = add(registry, u"school"_s);
        QVERIFY(QDir(registry.folderOf(id)).removeRecursively());
        QCOMPARE(removeProfile(registry, id), RegistryResult::Done);
        QVERIFY(registry.profiles().isEmpty());
    }

    void filesThatCannotBeDeletedKeepTheProfileInTheList()
    {
        const auto all = QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner;
        ProfileRegistry registry(m_path);
        const QUuid id = add(registry, u"school"_s, picture(Qt::red));
        const QString inside = registry.folderOf(id) + u"/records"_s;
        QVERIFY(QFile::setPermissions(inside, QFile::ReadOwner | QFile::ExeOwner));
        if (writeFile(inside + u"/test"_s, "")) {
            QVERIFY(QFile::setPermissions(inside, all));
            QSKIP("this user can write everywhere");
        }
        QCOMPARE(removeProfile(registry, id), RegistryResult::FilesLeft);
        QVERIFY(registry.profile(id)->halfDeleted);

        ProfileRegistry next(m_path);
        QVERIFY(next.profile(id)->halfDeleted);
        QVERIFY(next.leftovers().isEmpty());
        QCOMPARE(removeProfile(next, id), RegistryResult::FilesLeft);
        QVERIFY(QFile::setPermissions(inside, all));
        QCOMPARE(removeProfile(next, id), RegistryResult::Done);
        QVERIFY(next.profiles().isEmpty());
        QVERIFY(namesIn(foldersPath()).isEmpty());
        QVERIFY(namesIn(picturesPath()).isEmpty());
    }

    void pictureThatCannotBeDeletedKeepsTheProfileInTheList()
    {
        const auto all = QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner;
        ProfileRegistry registry(m_path);
        const QUuid id = add(registry, u"school"_s, picture(Qt::red));
        QVERIFY(QFile::setPermissions(picturesPath(), QFile::ReadOwner | QFile::ExeOwner));
        if (writeFile(picturesPath() + u"/test"_s, "")) {
            QVERIFY(QFile::setPermissions(picturesPath(), all));
            QSKIP("this user can write everywhere");
        }
        QCOMPARE(removeProfile(registry, id), RegistryResult::FilesLeft);
        QVERIFY(registry.profile(id)->halfDeleted);
        QVERIFY(QFile::setPermissions(picturesPath(), all));
        QCOMPARE(removeProfile(registry, id), RegistryResult::Done);
        QVERIFY(namesIn(picturesPath()).isEmpty());
    }

    // Wakaba ends after each step. The next one always knows how to go on.
    void removingGoesOnAfterAnEnd_data()
    {
        QTest::addColumn<bool>("folderIsGone");
        QTest::addColumn<bool>("pictureIsGone");
        QTest::newRow("only marked") << false << false;
        QTest::newRow("folder is gone") << true << false;
        QTest::newRow("picture is gone") << true << true;
    }

    void removingGoesOnAfterAnEnd()
    {
        QFETCH(bool, folderIsGone);
        QFETCH(bool, pictureIsGone);
        QUuid id;
        {
            ProfileRegistry registry(m_path);
            id = add(registry, u"school"_s, picture(Qt::red));
            add(registry, u"home"_s);
            QCOMPARE(registry.beginRemoving(id, u"school"_s), RegistryResult::Done);
            if (folderIsGone)
                QVERIFY(deleteWhatIsAt(registry.folderOf(id)));
            if (pictureIsGone)
                QVERIFY(deleteWhatIsAt(registry.profile(id)->picture));
        }
        ProfileRegistry next(m_path);
        QVERIFY(next.profile(id)->halfDeleted);
        QVERIFY(!next.profiles().last().halfDeleted);
        QCOMPARE(removeProfile(next, id), RegistryResult::Done);
        QCOMPARE(handlesOf(next), QStringList(u"home"_s));
        QVERIFY(namesIn(picturesPath()).isEmpty());
        QCOMPARE(namesIn(foldersPath()).size(), 1);
    }

    void removesOnlyWhatWasAskedAbout()
    {
        ProfileRegistry registry(m_path);
        const QUuid id = add(registry, u"school"_s);
        for (const QString &other : {u"School"_s, u"school "_s, u"home"_s, QString()}) {
            QCOMPARE(registry.beginRemoving(id, other), RegistryResult::HandleChanged);
            QVERIFY(!registry.profile(id)->halfDeleted);
        }
        // Nobody has begun, and the folder is there.
        QCOMPARE(registry.finishRemoving(id), RegistryResult::UnknownProfile);
        ProfileRegistry other(m_path);
        QCOMPARE(other.setHandle(id, u"home"_s), RegistryResult::Done);
        QCOMPARE(registry.beginRemoving(id, u"school"_s), RegistryResult::HandleChanged);
        QCOMPARE(registry.beginRemoving(QUuid::createUuid(), u"home"_s),
                 RegistryResult::UnknownProfile);
        QCOMPARE(readFile(registry.folderOf(id) + u"/records/data"_s), QByteArray("encrypted"));
        QCOMPARE(handlesOf(ProfileRegistry(m_path)), QStringList(u"home"_s));
        // That was asked already.
        QCOMPARE(registry.beginRemoving(id, u"home"_s), RegistryResult::Done);
        QCOMPARE(registry.beginRemoving(id, {}), RegistryResult::Done);
    }

    // An older Wakaba knows nothing of the mark, and reads the list all the same.
    void markIsOnlyOneMoreKey()
    {
        ProfileRegistry registry(m_path);
        const QUuid id = add(registry, u"school"_s);
        const QJsonObject before = onDisk();
        QVERIFY(!readFile(listPath()).contains("deleting"));
        QCOMPARE(registry.beginRemoving(id, u"school"_s), RegistryResult::Done);
        QJsonObject after = onDisk();
        QJsonObject entry = after[u"profiles"_s].toArray().first().toObject();
        QCOMPARE(entry.take(u"deleting"_s), QJsonValue(true));
        after[u"profiles"_s] = QJsonArray{entry};
        QCOMPARE(after, before);
    }

    // Whatever the list says.
    void pictureOfAnotherProfileStays()
    {
        ProfileRegistry registry(m_path);
        const QUuid school = add(registry, u"school"_s, picture(Qt::red));
        const QUuid home = add(registry, u"home"_s);
        QJsonObject list = onDisk();
        QJsonArray profiles = list[u"profiles"_s].toArray();
        QJsonObject second = profiles[1].toObject();
        second[u"picture"_s] = profiles[0].toObject()[u"picture"_s];
        profiles[1] = second;
        list[u"profiles"_s] = profiles;
        QVERIFY(writeFile(listPath(), QJsonDocument(list).toJson()));
        QCOMPARE(removeProfile(registry, school), RegistryResult::Done);
        QVERIFY(!registry.profile(home)->picture.isEmpty());
        QCOMPARE(namesIn(picturesPath()).size(), 1);
    }

    void handleCanBeCheckedForAProfile()
    {
        ProfileRegistry registry(m_path);
        const QUuid school = add(registry, u"school"_s);
        add(registry, u"home"_s);
        QCOMPARE(registry.checkHandle(u"School"_s), HandleProblem::Taken);
        QCOMPARE(registry.checkHandle(u"School"_s, school), HandleProblem::None);
        QCOMPARE(registry.checkHandle(u"HOME"_s, school), HandleProblem::Taken);
        QCOMPARE(registry.checkHandle(u" "_s, school), HandleProblem::Empty);
        QCOMPARE(registry.setHandle(school, u"School"_s), RegistryResult::Done);
        QCOMPARE(handlesOf(registry), QStringList({u"School"_s, u"home"_s}));
    }

    void reportsLeftoversAndKeepsThem()
    {
        QUuid folder;
        QString listedPicture;
        {
            ProfileRegistry registry(m_path);
            const QUuid school = add(registry, u"school"_s, picture(Qt::red));
            listedPicture = registry.profile(school)->picture;
            // Wakaba stops after the engine created a folder.
            folder = makeFolder(registry);
            // It is not a leftover while it is being created.
            QVERIFY(registry.leftovers().isEmpty());
        }
        const QString someId = idToText(QUuid::createUuid());
        const QString oldPicture = picturesPath() + u'/' + someId + u".png"_s;
        const QString halfPicture = oldPicture + u".AbCdEf"_s;
        QVERIFY(writeFile(oldPicture, "old"));
        QVERIFY(writeFile(halfPicture, "half"));
        // Not ours.
        QVERIFY(writeFile(foldersPath() + u"/.directory"_s, "x"));
        QVERIFY(QDir().mkpath(foldersPath() + u"/notes"_s));

        ProfileRegistry registry(m_path);
        QCOMPARE(registry.leftovers(),
                 QList<QString>({registry.folderOf(folder), oldPicture, halfPicture}));
        QCOMPARE(readFile(registry.folderOf(folder) + u"/records/data"_s), QByteArray("encrypted"));

        for (const QString &path :
             {listedPicture, foldersPath() + u"/notes"_s, foldersPath(), QString()}) {
            QVERIFY(!registry.removeLeftover(path));
        }
        QVERIFY(QFile::exists(listedPicture));

        QVERIFY(registry.removeLeftover(oldPicture));
        QVERIFY(!registry.removeLeftover(oldPicture));
        QVERIFY(!QFile::exists(oldPicture));
        QCOMPARE(registry.leftovers(), QList<QString>({registry.folderOf(folder), halfPicture}));

        // The folder can be used as well.
        QCOMPARE(registry.add(folder, u"found"_s), RegistryResult::Done);
        QCOMPARE(registry.leftovers(), QList<QString>({halfPicture}));
        QVERIFY(!registry.removeLeftover(registry.folderOf(folder)));
        QVERIFY(QFile::exists(registry.folderOf(folder)));
    }

    void invalidFileIsKeptUntilReset_data()
    {
        QTest::addColumn<QByteArray>("bytes");

        // Valid as it is; the rows below break one thing in it each.
        const QByteArray valid = R"({"version": 1, "profiles": [
            {"id": "11111111-2222-4333-8444-555555555555", "handle": "school",
             "picture": "99999999-2222-4333-8444-555555555555"},
            {"id": "aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee", "handle": "home"}]})";
        QTemporaryDir directory;
        QVERIFY(writeFile(directory.filePath(u"profiles.json"_s), valid));
        QCOMPARE(ProfileRegistry(directory.path()).profiles().size(), 2);

        const auto broken = [&](const char *name, const char *before, const char *after) {
            QVERIFY2(valid.contains(before), name);
            QTest::newRow(name) << QByteArray(valid).replace(before, after);
        };
        QTest::newRow("not json") << QByteArray("hello");
        QTest::newRow("empty") << QByteArray();
        QTest::newRow("empty object") << QByteArray("{}");
        QTest::newRow("cut") << valid.first(valid.size() / 2);
        QTest::newRow("list of windows") << QByteArray(R"({"version": 1, "windows": []})");
        broken("later version", R"("version": 1)", R"("version": 2)");
        broken("profiles are not a list", R"("profiles": [)", R"("profiles": 1, "other": [)");
        broken("profile is not an object", R"("handle": "home"})", R"("handle": "home"}, 1)");
        broken("id leads elsewhere", "11111111-2222-4333-8444-555555555555", "../../elsewhere");
        broken("id in braces", "11111111-2222-4333-8444-555555555555",
               "{11111111-2222-4333-8444-555555555555}");
        broken("id missing", R"("id": "1)", R"("other": "1)");
        broken("two with one id", "aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee",
               "11111111-2222-4333-8444-555555555555");
        broken("handle missing", R"("handle": "home")", R"("other": "home")");
        broken("handle with space around", R"("home")", R"(" home")");
        broken("handle with a line break", R"("home")", R"("ho\nme")");
        broken("handle too long", R"("home")", R"("homehomehomehomehomehomehomehomehome")");
        broken("two with one handle", R"("home")", R"("SCHOOL")");
        broken("picture leads elsewhere", "99999999-2222-4333-8444-555555555555", "../../photo");
        broken("picture is not an id", R"("99999999-2222-4333-8444-555555555555")", "null");
    }

    void invalidFileIsKeptUntilReset()
    {
        QFETCH(QByteArray, bytes);
        const QString folder = foldersPath() + u"/11111111-2222-4333-8444-555555555555"_s;
        QVERIFY(QDir().mkpath(folder));
        QVERIFY(writeFile(listPath(), bytes));
        ProfileRegistry registry(m_path);
        QCOMPARE(registry.fileStatus(), JsonFileStatus::Invalid);
        QVERIFY(registry.profiles().isEmpty());
        // Without the list, the folders are not leftovers.
        QVERIFY(registry.leftovers().isEmpty());
        QVERIFY(!registry.prepareNew());

        const QUuid id(u"11111111-2222-4333-8444-555555555555"_s);
        QCOMPARE(registry.add(id, u"school"_s, picture(Qt::red)), RegistryResult::FileNotUsable);
        QCOMPARE(registry.setHandle(id, u"new"_s), RegistryResult::FileNotUsable);
        QCOMPARE(registry.beginRemoving(id, u"school"_s), RegistryResult::FileNotUsable);
        QCOMPARE(registry.finishRemoving(id), RegistryResult::FileNotUsable);
        QCOMPARE(readFile(listPath()), bytes);
        QVERIFY(QFile::exists(folder));
        QVERIFY(namesIn(picturesPath()).isEmpty());

        QVERIFY(registry.reset());
        QCOMPARE(registry.fileStatus(), JsonFileStatus::Ok);
        QCOMPARE(registry.leftovers(), QList<QString>({folder}));
        QCOMPARE(registry.add(id, u"school"_s), RegistryResult::Done);
        QVERIFY(!registry.reset());
        QCOMPARE(handlesOf(ProfileRegistry(m_path)), QStringList(u"school"_s));
    }

    void changesMadeByOthersAreSeen()
    {
        ProfileRegistry first(m_path);
        const QUuid school = add(first, u"school"_s);
        ProfileRegistry second(m_path);
        const QUuid home = add(second, u"home"_s);
        const QUuid other = makeFolder(first);

        // first doesn't know that handle yet.
        QSignalSpy changed(&first, &ProfileRegistry::changed);
        QCOMPARE(first.add(other, u"Home"_s, picture(Qt::red)), RegistryResult::HandleTaken);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(handlesOf(first), QStringList({u"school"_s, u"home"_s}));
        QVERIFY(namesIn(picturesPath()).isEmpty());

        QCOMPARE(removeProfile(second, school), RegistryResult::Done);
        QCOMPARE(first.setHandle(school, u"new"_s), RegistryResult::UnknownProfile);
        QCOMPARE(first.profiles().size(), 1);
        QCOMPARE(first.profiles().first().id, home);
    }

    void removedHandlesAreAvailableToStaleReaders()
    {
        ProfileRegistry first(m_path);
        const QUuid home = add(first, u"home"_s);
        const QUuid school = add(first, u"school"_s);
        ProfileRegistry second(m_path);
        QCOMPARE(removeProfile(second, school), RegistryResult::Done);
        QCOMPARE(first.checkHandle(u"school"_s), HandleProblem::None);
        QCOMPARE(first.setHandle(home, u"school"_s), RegistryResult::Done);
        QCOMPARE(first.profile(home)->handle, u"school"_s);
    }

    void recoveredLeftoversAreNotDeleted_data()
    {
        QTest::addColumn<bool>("invalid");
        QTest::newRow("recovered") << false;
        QTest::newRow("unreadable registry") << true;
    }

    void recoveredLeftoversAreNotDeleted()
    {
        QFETCH(bool, invalid);
        ProfileRegistry creator(m_path);
        add(creator, u"home"_s);
        const QUuid id = makeFolder(creator);
        ProfileRegistry stale(m_path);
        QVERIFY(stale.leftovers().contains(stale.folderOf(id)));
        ProfileRegistry other(m_path);
        QCOMPARE(other.add(id, u"recovered"_s), RegistryResult::Done);
        if (invalid)
            QVERIFY(writeFile(listPath(), "not json"));
        QVERIFY(!stale.removeLeftover(stale.folderOf(id)));
        QCOMPARE(readFile(stale.folderOf(id) + u"/records/data"_s), QByteArray("encrypted"));
    }

    void resetNotifiesAboutReloadedProfiles()
    {
        ProfileRegistry stale(m_path);
        add(stale, u"home"_s);
        ProfileRegistry other(m_path);
        add(other, u"school"_s);
        QSignalSpy changed(&stale, &ProfileRegistry::changed);
        QVERIFY(!stale.reset());
        QCOMPARE(changed.count(), 1);
        QCOMPARE(stale.profiles().size(), 2);
    }

    void fileThatBecameInvalid()
    {
        ProfileRegistry registry(m_path);
        const QUuid id = add(registry, u"school"_s);
        QVERIFY(writeFile(listPath(), "hello"));
        QSignalSpy changed(&registry, &ProfileRegistry::changed);
        QCOMPARE(registry.beginRemoving(id, u"school"_s), RegistryResult::FileNotUsable);
        QCOMPARE(changed.count(), 1);
        QVERIFY(registry.profiles().isEmpty());
        QVERIFY(QFile::exists(registry.folderOf(id)));
        QCOMPARE(readFile(listPath()), QByteArray("hello"));
    }

    void failedWriteChangesNothing()
    {
        ProfileRegistry registry(m_path);
        const QUuid id = add(registry, u"school"_s, picture(Qt::red));
        const QUuid other = makeFolder(registry);
        const QList<Profile> before = registry.profiles();
        const QByteArray bytes = readFile(listPath());
        const auto all = QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner;
        QVERIFY(QFile::setPermissions(m_path, QFile::ReadOwner | QFile::ExeOwner));
        if (writeFile(m_path + u"/test"_s, "")) {
            QVERIFY(QFile::setPermissions(m_path, all));
            QSKIP("this user can write everywhere");
        }

        QSignalSpy changed(&registry, &ProfileRegistry::changed);
        QCOMPARE(registry.add(other, u"other"_s, picture(Qt::blue)), RegistryResult::WriteFailed);
        QCOMPARE(registry.setHandle(id, u"new"_s), RegistryResult::WriteFailed);
        QCOMPARE(registry.setPicture(id, {}), RegistryResult::WriteFailed);
        QCOMPARE(registry.beginRemoving(id, u"school"_s), RegistryResult::WriteFailed);
        QVERIFY(QFile::setPermissions(m_path, all));

        QCOMPARE(changed.count(), 0);
        QVERIFY(registry.profiles() == before);
        QCOMPARE(readFile(listPath()), bytes);
        QCOMPARE(namesIn(picturesPath()).size(), 1);
        QVERIFY(QFile::exists(registry.folderOf(id) + u"/records/data"_s));
    }

    void pictureThatCannotBeWritten()
    {
        ProfileRegistry registry(m_path);
        const QUuid id = add(registry, u"school"_s);
        QVERIFY(writeFile(picturesPath(), "a file, not a directory"));
        QCOMPARE(registry.setPicture(id, picture(Qt::red)), RegistryResult::WriteFailed);
        QCOMPARE(registry.profile(id)->picture, QString());
    }

    void noPlaceForFolders()
    {
        QVERIFY(QDir().mkpath(m_path));
        QVERIFY(writeFile(foldersPath(), "a file, not a directory"));
        QVERIFY(!ProfileRegistry(m_path).prepareNew());
    }
};

QTEST_GUILESS_MAIN(TestProfileRegistry)
#include "tst_profileregistry.moc"
