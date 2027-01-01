// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profileregistry.h"

#include "deletefiles.h"
#include "idtext.h"
#include "profilehandle.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonValue>
#include <QLockFile>
#include <QSaveFile>
#include <QSet>

#include <algorithm>
#include <memory>
#include <utility>

using namespace Qt::StringLiterals;

namespace wakaba {

struct ProfileRegistry::Entry
{
    QUuid id;
    QString handle;
    // The null id for none. Every picture gets an id of its own, so a new picture
    // never has the path of an old one.
    QUuid picture;
    QString iconId;
    QString colorId;
    bool halfDeleted = false;
};

namespace {

constexpr int formatVersion = 1;
constexpr int idLength = 36;

// Reference checks and file deletion share the same exclusion as registry edits.
// Reloading alone would still allow recovery between the check and the deletion.
std::unique_ptr<QLockFile> registryLock(const QString &directory)
{
    if (!QDir().mkpath(directory))
        return {};
    auto lock = std::make_unique<QLockFile>(directory + u"/profiles.lock"_s);
    lock->setStaleLockTime(0);
    return lock->tryLock() ? std::move(lock) : nullptr;
}

bool writePicture(const QString &path, const ProfilePicture &picture)
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(picture.png());
    return file.commit();
}

// The paths in directory that start with an id and are not in known. Everything
// else in there was not made by us.
QList<QString> unknownIn(const QDir &directory, const QSet<QString> &known)
{
    QList<QString> paths;
    const QStringList names = directory.entryList(
            QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &name : names) {
        if (idFromText(name.left(idLength)) && !known.contains(name))
            paths.append(directory.filePath(name));
    }
    return paths;
}

QString nameOfPicture(const QUuid &picture)
{
    return idToText(picture) + ".png"_L1;
}

} // namespace

std::optional<QList<ProfileRegistry::Entry>>
ProfileRegistry::entriesFromJson(const QJsonObject &json)
{
    const QJsonValue array = json.value("profiles"_L1);
    if (json.value("version"_L1) != QJsonValue(formatVersion) || !array.isArray())
        return std::nullopt;

    QList<Entry> entries;
    for (const QJsonValue item : array.toArray()) {
        const std::optional<QUuid> id = idFromText(item["id"_L1].toString());
        const QString handle = item["handle"_L1].toString();
        if (!id || indexOf(entries, *id) >= 0 || cleanHandle(handle) != handle
            || hasHandle(entries, handle)) {
            return std::nullopt;
        }
        Entry entry{.id = *id,
                    .handle = handle,
                    .picture = {},
                    .iconId = item["icon"_L1].toString(),
                    .colorId = item["color"_L1].toString(),
                    .halfDeleted = item["deleting"_L1].toBool()};
        const QJsonValue picture = item["picture"_L1];
        if (!picture.isUndefined()) {
            const std::optional<QUuid> pictureId = idFromText(picture.toString());
            if (!pictureId)
                return std::nullopt;
            entry.picture = *pictureId;
        }
        entries.append(entry);
    }
    return entries;
}

QJsonObject ProfileRegistry::entriesToJson(const QList<Entry> &entries)
{
    QJsonArray array;
    for (const Entry &entry : entries) {
        QJsonObject item{{"id"_L1, idToText(entry.id)}, {"handle"_L1, entry.handle}};
        if (!entry.picture.isNull())
            item.insert("picture"_L1, idToText(entry.picture));
        if (!entry.iconId.isEmpty())
            item.insert("icon"_L1, entry.iconId);
        if (!entry.colorId.isEmpty())
            item.insert("color"_L1, entry.colorId);
        if (entry.halfDeleted)
            item.insert("deleting"_L1, true);
        array.append(item);
    }
    return {{"version"_L1, formatVersion}, {"profiles"_L1, array}};
}

qsizetype ProfileRegistry::indexOf(const QList<Entry> &entries, const QUuid &id)
{
    const auto found = std::find_if(entries.begin(), entries.end(),
                                    [&](const Entry &entry) { return entry.id == id; });
    return found == entries.end() ? -1 : found - entries.begin();
}

bool ProfileRegistry::hasHandle(const QList<Entry> &entries, const QString &handle,
                                const QUuid &except)
{
    return std::any_of(entries.begin(), entries.end(), [&](const Entry &entry) {
        return entry.id != except && isSameHandle(entry.handle, handle);
    });
}

ProfileRegistry::ProfileRegistry(QString directory, QObject *parent)
    : QObject(parent),
      m_directory(std::move(directory)),
      m_file(m_directory + "/profiles.json"_L1,
             [](const QJsonObject &json) { return entriesFromJson(json).has_value(); }),
      m_leftovers(findLeftovers())
{
}

bool ProfileRegistry::reset()
{
    const auto lock = registryLock(m_directory);
    if (!lock)
        return false;
    const QList<Profile> before = profiles();
    const bool written = m_file.reset(entriesToJson({})) == JsonWriteResult::Written;
    m_leftovers = findLeftovers();
    if (profiles() != before)
        emit changed();
    return written;
}

QList<Profile> ProfileRegistry::profiles() const
{
    QList<Profile> profiles;
    for (const Entry &entry : entries()) {
        const QString picture = pathOfPicture(entry.picture);
        profiles.append({entry.id, entry.handle, QFileInfo(picture).isFile() ? picture : QString(),
                         folderOf(entry.id), entry.iconId, entry.colorId, entry.halfDeleted});
    }
    return profiles;
}

std::optional<Profile> ProfileRegistry::profile(const QUuid &id) const
{
    for (const Profile &profile : profiles()) {
        if (profile.id == id)
            return profile;
    }
    return std::nullopt;
}

QString ProfileRegistry::folderOf(const QUuid &id) const
{
    return m_directory + "/profiles/"_L1 + idToText(id);
}

HandleProblem ProfileRegistry::checkHandle(const QString &handle, const QUuid &except) const
{
    HandleProblem problem = HandleProblem::None;
    const std::optional<QString> clean = cleanHandle(handle, &problem);
    const JsonFile current(m_directory + u"/profiles.json"_s);
    const auto entries = entriesFromJson(current.content()).value_or(QList<Entry>());
    return clean && hasHandle(entries, *clean, except) ? HandleProblem::Taken : problem;
}

std::optional<QUuid> ProfileRegistry::prepareNew() const
{
    // Without a list to put it in, there is no use in creating one.
    if (!m_file.isUsable())
        return std::nullopt;
    const QUuid id = QUuid::createUuid();
    return QDir().mkpath(QFileInfo(folderOf(id)).path()) ? std::optional(id) : std::nullopt;
}

RegistryResult ProfileRegistry::add(const QUuid &id, const QString &handle,
                                    const std::optional<ProfilePicture> &picture,
                                    const QString &colorId)
{
    const auto lock = registryLock(m_directory);
    if (!lock)
        return RegistryResult::WriteFailed;
    const std::optional<QString> clean = cleanHandle(handle);
    if (!clean)
        return RegistryResult::InvalidHandle;
    if (id.isNull() || !isRealDirectory(folderOf(id)))
        return RegistryResult::NoFolder;

    const auto edit = [&](QList<Entry> &entries, const QUuid &pictureId) {
        if (indexOf(entries, id) >= 0)
            return RegistryResult::AlreadyListed;
        if (hasHandle(entries, *clean))
            return RegistryResult::HandleTaken;
        entries.append({id, *clean, pictureId, picture ? picture->iconId() : QString(), colorId});
        return RegistryResult::Done;
    };
    return change(edit, picture);
}

RegistryResult ProfileRegistry::setHandle(const QUuid &id, const QString &handle)
{
    const auto lock = registryLock(m_directory);
    if (!lock)
        return RegistryResult::WriteFailed;
    const std::optional<QString> clean = cleanHandle(handle);
    if (!clean)
        return RegistryResult::InvalidHandle;

    return change([&](QList<Entry> &entries, const QUuid &) {
        const qsizetype index = indexOf(entries, id);
        if (index < 0)
            return RegistryResult::UnknownProfile;
        if (hasHandle(entries, *clean, id))
            return RegistryResult::HandleTaken;
        entries[index].handle = *clean;
        return RegistryResult::Done;
    });
}

RegistryResult ProfileRegistry::setPicture(const QUuid &id,
                                           const std::optional<ProfilePicture> &picture)
{
    const auto lock = registryLock(m_directory);
    if (!lock)
        return RegistryResult::WriteFailed;
    QUuid before;
    const auto edit = [&](QList<Entry> &entries, const QUuid &pictureId) {
        const qsizetype index = indexOf(entries, id);
        if (index < 0)
            return RegistryResult::UnknownProfile;
        before = std::exchange(entries[index].picture, pictureId);
        entries[index].iconId = picture ? picture->iconId() : QString();
        return RegistryResult::Done;
    };
    const RegistryResult result = change(edit, picture);
    // If this fails, the old picture is found at the next start.
    if (result == RegistryResult::Done && !before.isNull())
        deleteWhatIsAt(pathOfPicture(before));
    return result;
}

RegistryResult ProfileRegistry::setColor(const QUuid &id, const QString &colorId)
{
    const auto lock = registryLock(m_directory);
    if (!lock)
        return RegistryResult::WriteFailed;
    return change([&](QList<Entry> &entries, const QUuid &) {
        const qsizetype index = indexOf(entries, id);
        if (index < 0)
            return RegistryResult::UnknownProfile;
        entries[index].colorId = colorId;
        return RegistryResult::Done;
    });
}

RegistryResult ProfileRegistry::beginRemoving(const QUuid &id, const QString &handle)
{
    const auto lock = registryLock(m_directory);
    if (!lock)
        return RegistryResult::WriteFailed;
    return change([&](QList<Entry> &entries, const QUuid &) {
        const qsizetype index = indexOf(entries, id);
        if (index < 0)
            return RegistryResult::UnknownProfile;
        if (!entries.at(index).halfDeleted && entries.at(index).handle != handle)
            return RegistryResult::HandleChanged;
        entries[index].halfDeleted = true;
        return RegistryResult::Done;
    });
}

RegistryResult ProfileRegistry::finishRemoving(const QUuid &id)
{
    const auto lock = registryLock(m_directory);
    if (!lock)
        return RegistryResult::WriteFailed;
    refresh();
    if (!m_file.isUsable())
        return RegistryResult::FileNotUsable;
    const QList<Entry> now = entries();
    const qsizetype index = indexOf(now, id);
    if (index < 0 || !now.at(index).halfDeleted)
        return RegistryResult::UnknownProfile;
    const QFileInfo folder(folderOf(id));
    if (folder.exists() || folder.isSymLink())
        return RegistryResult::FilesLeft;
    const QUuid picture = now.at(index).picture;
    // Whatever the list says: what another profile has isn't deleted.
    const bool isShared = std::any_of(now.begin(), now.end(), [&](const Entry &entry) {
        return entry.id != id && entry.picture == picture;
    });
    if (!picture.isNull() && !isShared && !deleteWhatIsAt(pathOfPicture(picture)))
        return RegistryResult::FilesLeft;
    return change([&](QList<Entry> &entries, const QUuid &) {
        const qsizetype current = indexOf(entries, id);
        if (current < 0)
            return RegistryResult::UnknownProfile;
        entries.removeAt(current);
        return RegistryResult::Done;
    });
}

bool ProfileRegistry::removeLeftover(const QString &path)
{
    const auto lock = registryLock(m_directory);
    if (!lock)
        return false;
    refresh();
    if (!m_leftovers.contains(path) || !findLeftovers().contains(path) || !deleteWhatIsAt(path))
        return false;
    m_leftovers.removeOne(path);
    return true;
}

QList<ProfileRegistry::Entry> ProfileRegistry::entries() const
{
    return entriesFromJson(m_file.content()).value_or(QList<Entry>());
}

void ProfileRegistry::refresh()
{
    const QList<Profile> before = profiles();
    m_file = JsonFile(m_directory + u"/profiles.json"_s,
                      [](const QJsonObject &json) { return entriesFromJson(json).has_value(); });
    if (profiles() != before)
        emit changed();
}

RegistryResult ProfileRegistry::change(const Edit &edit,
                                       const std::optional<ProfilePicture> &picture)
{
    refresh();
    const bool copy = picture && picture->iconId().isEmpty();
    const QUuid pictureId = copy ? QUuid::createUuid() : QUuid();
    // Try it first, so that nothing is written for a change that can't be made.
    if (m_file.isUsable()) {
        QList<Entry> tried = entries();
        if (const RegistryResult result = edit(tried, pictureId); result != RegistryResult::Done)
            return result;
    }

    if (copy && !writePicture(pathOfPicture(pictureId), *picture))
        return RegistryResult::WriteFailed;
    const QList<Profile> before = profiles();
    const RegistryResult result = writeChange(edit, pictureId);
    if (copy && result != RegistryResult::Done)
        deleteWhatIsAt(pathOfPicture(pictureId));

    // A folder that was left can be the one of an added profile now.
    const QList<QString> stillLeft = findLeftovers();
    m_leftovers.removeIf([&](const QString &path) { return !stillLeft.contains(path); });
    if (profiles() != before)
        emit changed();
    return result;
}

RegistryResult ProfileRegistry::writeChange(const Edit &edit, const QUuid &picture)
{
    RegistryResult result = RegistryResult::Done;
    const JsonWriteResult written = m_file.update([&](QJsonObject &content) {
        // This is what is in the file now, which can differ from what was tried.
        QList<Entry> current = entriesFromJson(content).value_or(QList<Entry>());
        QList<Entry> edited = current;
        result = edit(edited, picture);
        content = entriesToJson(result == RegistryResult::Done ? edited : current);
    });
    switch (written) {
    case JsonWriteResult::Written:
        return result;
    case JsonWriteResult::Refused:
        return RegistryResult::FileNotUsable;
    case JsonWriteResult::Failed:
        break;
    }
    return RegistryResult::WriteFailed;
}

QString ProfileRegistry::pathOfPicture(const QUuid &picture) const
{
    return picture.isNull() ? QString() : m_directory + "/pictures/"_L1 + nameOfPicture(picture);
}

QList<QString> ProfileRegistry::findLeftovers() const
{
    // Without the list, nobody can say what is left over.
    if (!m_file.isUsable())
        return {};
    QSet<QString> folders;
    QSet<QString> pictures;
    for (const Entry &entry : entries()) {
        folders.insert(idToText(entry.id));
        if (!entry.picture.isNull())
            pictures.insert(nameOfPicture(entry.picture));
    }
    return unknownIn(QDir(m_directory + "/profiles"_L1), folders)
            + unknownIn(QDir(m_directory + "/pictures"_L1), pictures);
}

} // namespace wakaba
