// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "downloadlist.h"

#include "filename.h"
#include "savefolders.h"
#include "savepublications.h"

#include <QDir>
#include <QFileInfo>

#include <algorithm>
#include <utility>

namespace wakaba {

// A page that asks once more after this many may be told to stop.
constexpr int refusalsBeforeStop = 2;

DownloadList::DownloadList(QObject *parent) : DownloadList(usualSaveFolders(), parent) { }

DownloadList::DownloadList(QStringList folders, QObject *parent, SaveCopyStep copyStep)
    : QAbstractListModel(parent),
      m_folders(std::move(folders)),
      m_publications(std::make_unique<SavePublications>(std::move(copyStep)))
{
    connect(m_publications.get(), &SavePublications::finished, this,
            [this](Id id, const SavePublicationResult &result) {
                if (m_retired || rowOf(id, Saving) < 0)
                    return;
                if (result.cancelled) {
                    if (!result.incomplete.isEmpty())
                        setFailed(id, SaveProblem::Other, {}, result.incomplete);
                    else {
                        remove(rowOf(id, Saving));
                        askNext();
                    }
                    return;
                }
                if (result.problem)
                    setFailed(id, *result.problem, result.retained, result.incomplete);
                else
                    setSaved(id, result.path);
            });
}

DownloadList::~DownloadList()
{
    for (const auto &entries : {std::exchange(m_waiting, {}), std::exchange(m_entries, {})}) {
        for (const Entry &entry : entries) {
            if (entry.phase == Asking || entry.phase == Saving)
                entry.offer.cancel();
        }
    }
}

int DownloadList::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_entries.size());
}

QVariant DownloadList::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};
    const Entry &entry = m_entries.at(index.row());
    switch (role) {
    case IdRole:
        return entry.id;
    case PhaseRole:
        return entry.phase;
    case Qt::DisplayRole:
    case FileNameRole:
        return entry.fileName;
    case FoldersRole: {
        QStringList shown;
        for (const QString &folder : entry.folders)
            shown << shownPath(folder, QDir::homePath());
        return shown;
    }
    case FolderRole:
        return entry.folder;
    case SizeRole:
        return entry.offer.size;
    case ProgressRole:
        return entry.progress;
    case PathRole:
        return shownPath(entry.path, QDir::homePath());
    case ProblemRole:
        return entry.problem;
    case CanStopRole:
        return entry.phase == Asking && entry.offer.source
                && entry.offer.source->refused >= refusalsBeforeStop;
    default:
        return {};
    }
}

QHash<int, QByteArray> DownloadList::roleNames() const
{
    return {
            {IdRole, "downloadId"},     {PhaseRole, "phase"},   {FileNameRole, "fileName"},
            {FoldersRole, "folders"},   {FolderRole, "folder"}, {SizeRole, "size"},
            {ProgressRole, "progress"}, {PathRole, "path"},     {ProblemRole, "problem"},
            {CanStopRole, "canStop"},
    };
}

int DownloadList::saving() const
{
    return int(std::ranges::count(m_entries, Saving, &Entry::phase));
}

QStringList DownloadList::savingNames() const
{
    QStringList names;
    for (const Entry &entry : m_entries) {
        if (entry.phase == Saving)
            names.append(QFileInfo(entry.path).fileName());
    }
    return names;
}

void DownloadList::save(qint64 id, const QString &fileName, int folder)
{
    const int row = rowOf(id, Asking);
    if (row < 0 || folder < 0 || folder >= m_entries.at(row).folders.size())
        return;
    Entry &entry = m_entries[row];
    const QString path = entry.folders.at(folder);
    // Only this one: a folder of the user's own that is gone may have been on a disk that
    // is gone.
    if (path == m_folders.value(0))
        QDir().mkpath(path);
    if (entry.offer.source)
        entry.offer.source->refused = 0;

    const auto result = entry.offer.save(path, safeFileName(fileName));
    if (const auto *problem = std::get_if<SaveProblem>(&result)) {
        entry.problem = describe(*problem);
        change(row, Failed);
    } else {
        entry.path = std::get<QString>(result);
        change(row, Saving);
    }
    askNext();
}

void DownloadList::addFolder(qint64 id, const QUrl &folder)
{
    const int row = rowOf(id, Asking);
    if (row < 0 || !folder.isLocalFile())
        return;
    Entry &entry = m_entries[row];
    const QString path = QDir::cleanPath(folder.toLocalFile());
    if (!entry.folders.contains(path))
        entry.folders << path;
    entry.folder = int(entry.folders.indexOf(path));
    emit dataChanged(index(row), index(row), {FoldersRole, FolderRole});
}

void DownloadList::cancel(qint64 id)
{
    if (m_publications->cancel(id))
        return; // Still saving until its worker has stopped and emptied its own output.
    int row = rowOf(id, Asking);
    if (row >= 0 && m_entries.at(row).offer.source)
        ++m_entries.at(row).offer.source->refused;
    if (row < 0)
        row = rowOf(id, Saving);
    if (row >= 0) {
        const auto end = m_entries.at(row).offer.cancel;
        remove(row);
        end();
        askNext();
        return;
    }
    const auto waiting = std::ranges::find(m_waiting, id, &Entry::id);
    if (waiting != m_waiting.end()) {
        const auto end = waiting->offer.cancel;
        m_waiting.erase(waiting);
        end();
    }
}

void DownloadList::stopAsking(qint64 id)
{
    const int row = rowOf(id, Asking);
    if (row < 0)
        return;
    if (const auto source = m_entries.at(row).offer.source) {
        source->stopped = true;
        // The waiting ones first, so that none of them is asked about now.
        QList<Id> ids;
        for (const Entry &entry : std::as_const(m_waiting)) {
            if (entry.offer.source == source)
                ids << entry.id;
        }
        for (const Id waiting : std::as_const(ids))
            cancel(waiting);
    }
    cancel(id);
}

void DownloadList::dismiss(qint64 id)
{
    const int row = std::max(rowOf(id, Saved), rowOf(id, Failed));
    if (row >= 0)
        remove(row);
}

void DownloadList::cancelAll()
{
    // The waiting ones first, so that none of them is asked about now.
    QList<Id> ids;
    for (const auto &entries : {m_waiting, m_entries}) {
        for (const Entry &entry : entries)
            ids << entry.id;
    }
    for (const Id id : std::as_const(ids))
        cancel(id);
}

void DownloadList::retire()
{
    m_retired = true;
    cancelAll();
    const bool hadSaving = saving() > 0;
    beginResetModel();
    m_entries.clear();
    endResetModel();
    if (hadSaving)
        emit savingChanged();
}

DownloadList::Id DownloadList::add(Offer offer)
{
    if (m_retired) {
        offer.cancel();
        return 0;
    }
    Entry entry;
    entry.id = ++m_lastId;
    entry.fileName = safeFileName(offer.fileName);
    entry.folders = m_folders;
    entry.offer = std::move(offer);
    m_waiting << std::move(entry);
    emit workStarted();
    askNext();
    return m_lastId;
}

bool DownloadList::isWaiting(Id id) const
{
    return std::ranges::find(m_waiting, id, &Entry::id) != m_waiting.end();
}

void DownloadList::setProgress(Id id, qint64 received, qint64 total)
{
    const int row = rowOf(id, Saving);
    if (row < 0)
        return;
    // What a site says about the size doesn't have to be true.
    const double progress = total > 0 ? std::clamp(double(received) / double(total), 0., 1.) : -1;
    if (std::exchange(m_entries[row].progress, progress) != progress)
        emit dataChanged(index(row), index(row), {ProgressRole});
}

void DownloadList::setSaved(Id id, const QString &path)
{
    const int row = rowOf(id, Saving);
    if (row < 0)
        return;
    m_entries[row].path = path;
    m_entries[row].progress = 1;
    change(row, Saved);
}

void DownloadList::publish(Id id, SaveTarget target)
{
    if (!m_retired && rowOf(id, Saving) >= 0) {
        setProgress(id, 0, 0);
        m_publications->start(id, std::move(target));
    }
}

void DownloadList::setFailed(Id id, SaveProblem problem, const QString &retainedPath,
                             const QString &incompletePath)
{
    QString message = retainedPath.isEmpty()
            ? describe(problem)
            : tr("%1 The complete file is kept at %2.")
                      .arg(describe(problem), shownPath(retainedPath, QDir::homePath()));
    if (!incompletePath.isEmpty())
        message += tr(" An incomplete entry is left at %1.")
                           .arg(shownPath(incompletePath, QDir::homePath()));
    // The user didn't see this one yet, but did start it.
    const auto waiting = std::ranges::find(m_waiting, id, &Entry::id);
    if (waiting != m_waiting.end()) {
        Entry entry = *waiting;
        m_waiting.erase(waiting);
        entry.phase = Failed;
        entry.problem = message;
        if (!retainedPath.isEmpty())
            entry.path = retainedPath;
        append(std::move(entry));
        return;
    }
    const int row = std::max(rowOf(id, Asking), rowOf(id, Saving));
    if (row < 0)
        return;
    m_entries[row].problem = message;
    if (!retainedPath.isEmpty())
        m_entries[row].path = retainedPath;
    change(row, Failed);
    askNext();
}

int DownloadList::rowOf(Id id, Phase phase) const
{
    const auto entry = std::ranges::find(m_entries, id, &Entry::id);
    return entry != m_entries.end() && entry->phase == phase ? int(entry - m_entries.begin()) : -1;
}

void DownloadList::change(int row, Phase phase)
{
    const int before = saving();
    const bool startsSaving = phase == Saving && m_entries.at(row).phase != Saving;
    m_entries[row].phase = phase;
    // Its page may be gone long before the user takes the row away.
    if (phase == Saved || phase == Failed)
        m_entries[row].offer = {.fileName = {},
                                .size = m_entries.at(row).offer.size,
                                .save = {},
                                .cancel = {},
                                .source = {}};
    emit dataChanged(index(row), index(row));
    if (saving() != before)
        emit savingChanged();
    if (startsSaving)
        emit workStarted();
}

void DownloadList::remove(int row)
{
    const int before = saving();
    beginRemoveRows({}, row, row);
    m_entries.removeAt(row);
    endRemoveRows();
    if (saving() != before)
        emit savingChanged();
}

void DownloadList::append(Entry entry)
{
    beginInsertRows({}, int(m_entries.size()), int(m_entries.size()));
    m_entries << std::move(entry);
    endInsertRows();
}

void DownloadList::askNext()
{
    if (!m_waiting.isEmpty()
        && std::ranges::find(m_entries, Asking, &Entry::phase) == m_entries.end())
        append(m_waiting.takeFirst());
}

} // namespace wakaba
