// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QLockFile>
#include <QString>

#include <memory>

namespace wakaba {

// The cleanup lock is user-private, independent of the shared temporary root.
QString privateFolderLockPath(const QString &parent);

// A temporary folder for this run of the program, which only this user can read. It is
// removed at the end.
//
// A program that ended badly leaves its folder behind; the next one removes it. The folders
// of others that still run are left alone.
class PrivateFolder
{
public:
    enum class Cleanup { OnCreation, AtStartup };
    // Makes the folder in this one, and removes the leftovers there.
    explicit PrivateFolder(const QString &parent, bool retainable = false,
                           Cleanup cleanup = Cleanup::OnCreation);
    ~PrivateFolder();

    PrivateFolder(const PrivateFolder &) = delete;
    PrivateFolder &operator=(const PrivateFolder &) = delete;

    // Empty when the folder couldn't be made.
    QString path() const { return m_path; }
    // Mark an explicitly retained complete download. Never swept on next start.
    bool keep();
    static void clean(const QString &parent);

private:
    static void removeLeftovers(const QString &parent, const QString &ownPath = {});

    QString m_path;
    // Says that somebody still uses the folder.
    std::unique_ptr<QLockFile> m_lock;
    bool m_kept = false;
};

} // namespace wakaba
