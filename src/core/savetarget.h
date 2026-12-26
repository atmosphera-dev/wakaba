// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "saveproblem.h"

#include <QString>

#include <optional>
#include <variant>

namespace wakaba {

// A place for a file that arrives bit by bit.
//
// The name is taken at once by an empty file, so nothing else can get it meanwhile. What
// arrives goes into a hidden working file beside it, which takes its place when all is
// there. A file that existed before is never touched. Unless finished, both are removed
// again.
class SaveTarget
{
public:
    // Takes the first free one of "name", "name (1)" and so on. The name has to be safe.
    static std::variant<SaveTarget, SaveProblem> create(const QString &folder, const QString &name);

    SaveTarget(SaveTarget &&other) noexcept;
    SaveTarget &operator=(SaveTarget &&other) noexcept;
    ~SaveTarget();

    // The file as it will be in the end.
    QString path() const { return m_path; }
    // The file to write to. It doesn't exist yet: Alloy takes another name when it does.
    QString workingPath() const { return m_workingPath; }

    // Puts the working file in its place. If something else took that meanwhile, it gets
    // the next free name, and path() changes.
    std::optional<SaveProblem> finish();

private:
    SaveTarget(QString folder, QString name);

    std::optional<SaveProblem> takeName();
    void discard();

    QString m_folder;
    QString m_name;
    QString m_path;
    // Whether the empty file at m_path is ours to remove.
    bool m_nameTaken = false;
    // Empty when finished.
    QString m_workingPath;
};

} // namespace wakaba
