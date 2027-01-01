// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "jsonfile.h"
#include "profilehandle.h"
#include "profilepicture.h"

#include <QList>
#include <QObject>
#include <QString>
#include <QUuid>

#include <functional>
#include <optional>

namespace wakaba {

// What is known about a profile while it is locked. The list of profiles is
// stored unencrypted, so nothing may be added here that says what a profile is
// used for or when: no addresses, times or settings.
struct Profile
{
    QUuid id;
    QString handle;
    // The path of the picture, or empty for a profile without one.
    QString picture;
    QString folder;
    QString iconId;
    // The color of the window around the page, by its name. Empty for the one that goes with the
    // picture, and so is one that this version doesn't know.
    QString colorId;
    // Its files are being deleted, or that has failed. It can't be used any more, only deleted.
    bool halfDeleted = false;

    bool operator==(const Profile &) const = default;
};

enum class RegistryResult {
    Done,
    InvalidHandle,
    HandleTaken,
    UnknownProfile,
    AlreadyListed,
    // There is no folder with the profile's data.
    NoFolder,
    // The list is unreadable or invalid; see ProfileRegistry::reset().
    FileNotUsable,
    WriteFailed,
    // It is another handle than the one that was asked about.
    HandleChanged,
    // Some files of the profile are still there, so it stays in the list.
    FilesLeft,
};

// The profiles that exist, in a directory with
//   profiles.json   the list
//   pictures/       our copies of the pictures
//   profiles/       one folder for each profile, named by its id
class ProfileRegistry : public QObject
{
    Q_OBJECT

public:
    // Reads the list.
    explicit ProfileRegistry(QString directory, QObject *parent = nullptr);

    // Anything but Ok or Missing means that profiles() is empty for that reason.
    JsonFileStatus fileStatus() const { return m_file.status(); }
    // Replaces an unreadable or invalid list with an empty one. The profiles
    // themselves stay, and are then in leftovers().
    bool reset();

    // In the order they were added.
    QList<Profile> profiles() const;
    std::optional<Profile> profile(const QUuid &id) const;
    // Where the data of a profile is, whether it is in the list or not.
    QString folderOf(const QUuid &id) const;

    // Why a new profile, or the one with this id, could not have this handle now.
    HandleProblem checkHandle(const QString &handle, const QUuid &except = {}) const;

    // Returns the id for a new profile, whose folder can then be created. Returns
    // nothing if the list is not usable or there can't be any folders.
    std::optional<QUuid> prepareNew() const;
    // Adds a profile whose folder exists.
    RegistryResult add(const QUuid &id, const QString &handle,
                       const std::optional<ProfilePicture> &picture = {},
                       const QString &colorId = {});
    RegistryResult setHandle(const QUuid &id, const QString &handle);
    // Without a picture, the profile goes back to the default.
    RegistryResult setPicture(const QUuid &id, const std::optional<ProfilePicture> &picture);
    // Stays when the picture is changed. An empty one goes back to the one of the picture.
    RegistryResult setColor(const QUuid &id, const QString &colorId);
    // Deleting a profile, which must be locked. First it is only marked, if it still has this
    // handle; for one that is marked already, that was asked before. Then somebody deletes its folder; after that, its picture goes, and it leaves the
    // list. Whatever fails or ends in between, it stays in the list as half deleted, and both can
    // be called again.
    RegistryResult beginRemoving(const QUuid &id, const QString &handle);
    RegistryResult finishRemoving(const QUuid &id);

    // Folders of profiles and pictures that were not in the list when it was read,
    // for example because Wakaba stopped while creating or removing a profile. A
    // folder can hold everything a profile remembers, so nothing is deleted before
    // somebody says so. Such a folder can also be given to add().
    QList<QString> leftovers() const { return m_leftovers; }
    // Deletes one of leftovers().
    bool removeLeftover(const QString &path);

signals:
    // The list is different now.
    void changed();

private:
    struct Entry;
    // Changes the entries, or says why not. picture is the id of the new picture, if any.
    using Edit = std::function<RegistryResult(QList<Entry> &entries, const QUuid &picture)>;

    static std::optional<QList<Entry>> entriesFromJson(const QJsonObject &json);
    static QJsonObject entriesToJson(const QList<Entry> &entries);
    static qsizetype indexOf(const QList<Entry> &entries, const QUuid &id);
    static bool hasHandle(const QList<Entry> &entries, const QString &handle,
                          const QUuid &except = {});

    QList<Entry> entries() const;
    void refresh();
    RegistryResult change(const Edit &edit, const std::optional<ProfilePicture> &picture = {});
    RegistryResult writeChange(const Edit &edit, const QUuid &picture);
    QString pathOfPicture(const QUuid &picture) const;
    QList<QString> findLeftovers() const;

    QString m_directory;
    JsonFile m_file;
    QList<QString> m_leftovers;
};

} // namespace wakaba
