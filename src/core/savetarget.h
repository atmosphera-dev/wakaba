// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "saveproblem.h"
#include "savecopy.h"

#include <QString>

#include <memory>
#include <atomic>
#include <optional>
#include <variant>

class QTemporaryDir;

namespace wakaba {
class PrivateFolder;

// A place for a file that arrives bit by bit.
//
// What arrives goes into a private working directory. The final name is only a proposal
// until publication: publication never replaces an existing entry, and cancellation never
// removes anything at that name. Simultaneous saves in this process choose distinct names.
class SaveTarget
{
public:
    // Takes the first free one of "name", "name (1)" and so on. The name has to be safe.
    static std::variant<SaveTarget, SaveProblem> create(const QString &folder, const QString &name);
    static void cleanCache();

    SaveTarget(SaveTarget &&other) noexcept;
    SaveTarget &operator=(SaveTarget &&other) noexcept;
    ~SaveTarget();

    // The file as it will be in the end.
    QString path() const { return m_path; }
    // The file to write to, inside the private directory. It doesn't exist yet.
    QString workingPath() const { return m_workingPath; }
    // A complete file retained after publication failed. It survives this target.
    QString retainedPath() const { return m_completeKept ? m_workingPath : QString(); }
    QString incompletePath() const { return m_incompletePath; }

    // Puts the working file in its place. If something else took that meanwhile, it gets
    // the next free name, and path() changes.
    // Called by a publication worker, never by the GUI thread.
    std::optional<SaveProblem> finish(const std::atomic_bool *cancelled = nullptr,
                                      const SaveCopyStep &step = {});

private:
    SaveTarget(QString folder, QString name);

    std::optional<SaveProblem> takeName();
    void releaseName();
    void discard();
    bool keepComplete();

    QString m_folder;
    QString m_name;
    QString m_path;
    // Whether this process has provisionally chosen m_path.
    bool m_nameTaken = false;
    // Empty when finished.
    QString m_workingPath;
    std::unique_ptr<QTemporaryDir> m_workingFolder;
    std::unique_ptr<PrivateFolder> m_cacheFolder;
    bool m_completeKept = false;
    QString m_incompletePath;
};

} // namespace wakaba
