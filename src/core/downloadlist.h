// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "saveproblem.h"
#include "savecopy.h"

#include <QAbstractListModel>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <functional>
#include <memory>
#include <variant>

namespace wakaba {
class SaveTarget;
class SavePublications;

// The downloads of one window, in memory only: what is asked, what is being saved, and how
// it ended.
//
// One question is shown at a time; other downloads wait until it is answered. Downloads
// belong to the window and not to the page they came from. When the list is destroyed, the
// unfinished ones are cancelled.
class DownloadList : public QAbstractListModel
{
    Q_OBJECT
    // How many files are being saved right now.
    Q_PROPERTY(int saving READ saving NOTIFY savingChanged)

public:
    using Id = qint64;

    // In the order of DownloadStrip.Phase.
    enum Phase {
        Asking,
        Saving,
        Saved,
        Failed,
    };
    Q_ENUM(Phase)

    enum Role {
        IdRole = Qt::UserRole + 1,
        PhaseRole,
        // Safe to use as it is.
        FileNameRole,
        // The folders to choose from, as shown, and the row of the chosen one.
        FoldersRole,
        FolderRole,
        // In bytes, or -1.
        SizeRole,
        // From 0 to 1, or -1 when it can't be known.
        ProgressRole,
        // Where the file is saved, as shown.
        PathRole,
        ProblemRole,
        // Whether the page asks although the user keeps saying no.
        CanStopRole,
    };
    Q_ENUM(Role)

    // One page that offers downloads, for as long as the user is on it.
    struct Source
    {
        // How often the user said no since they saved something from it.
        int refused = 0;
        // It is not asked about any more.
        bool stopped = false;
    };

    // A download as its page offers it. Neither function calls the list back.
    struct Offer
    {
        // As the site suggests it; not to be trusted.
        QString fileName;
        qint64 size = -1;
        // Starts saving under this name, or the next free one, and returns the path. After
        // a problem the download is over.
        std::function<std::variant<QString, SaveProblem>(const QString &folder,
                                                         const QString &safeName)>
                save;
        // Ends the download and removes what was saved of it.
        std::function<void()> cancel;
        // Missing when nobody has to know.
        std::shared_ptr<Source> source = {};
    };

    explicit DownloadList(QObject *parent = nullptr);
    // With folders of one's own; the first one is made when it is needed.
    explicit DownloadList(QStringList folders, QObject *parent = nullptr,
                          SaveCopyStep copyStep = {});
    ~DownloadList() override;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int saving() const;
    // The names of these files.
    QStringList savingNames() const;

    // For the user's answers. An answer that doesn't fit the phase is ignored.
    Q_INVOKABLE void save(qint64 id, const QString &fileName, int folder);
    // Adds a folder to one question and chooses it.
    Q_INVOKABLE void addFolder(qint64 id, const QUrl &folder);
    Q_INVOKABLE void cancel(qint64 id);
    // Cancels one question and all later ones of its page, until the user goes somewhere.
    Q_INVOKABLE void stopAsking(qint64 id);
    // Takes an ended download out of the list. The file stays.
    Q_INVOKABLE void dismiss(qint64 id);
    // Cancels all that aren't finished.
    Q_INVOKABLE void cancelAll();
    // End unfinished offers and discard completed names/paths as well.
    Q_INVOKABLE void retire();

    // For the page the download comes from. What is not in the list anymore is ignored.
    Id add(Offer offer);
    // Whether the user has not seen it yet.
    bool isWaiting(Id id) const;
    void setProgress(Id id, qint64 received, qint64 total);
    void setSaved(Id id, const QString &path);
    void publish(Id id, SaveTarget target);
    // A complete file can survive a publication failure; tell the user where it is.
    void setFailed(Id id, SaveProblem problem, const QString &retainedPath = {},
                   const QString &incompletePath = {});

signals:
    void savingChanged();
    // New offers and starts of saving invalidate earlier destructive-action consent.
    void workStarted();

private:
    struct Entry
    {
        Id id = 0;
        Phase phase = Asking;
        Offer offer;
        QString fileName;
        QStringList folders;
        int folder = 0;
        double progress = -1;
        QString path;
        QString problem;
    };

    int rowOf(Id id, Phase phase) const;
    void change(int row, Phase phase);
    void remove(int row);
    void append(Entry entry);
    void askNext();

    QStringList m_folders;
    QList<Entry> m_entries;
    QList<Entry> m_waiting;
    Id m_lastId = 0;
    bool m_retired = false;
    std::unique_ptr<SavePublications> m_publications;
};

} // namespace wakaba
