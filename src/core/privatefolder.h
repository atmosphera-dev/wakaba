// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QLockFile>
#include <QString>

#include <memory>

namespace wakaba {

// A temporary folder for this run of the program, which only this user can read. It is
// removed at the end.
//
// A program that ended badly leaves its folder behind; the next one removes it. The folders
// of others that still run are left alone.
class PrivateFolder
{
public:
    // Makes the folder in this one, and removes the leftovers there.
    explicit PrivateFolder(const QString &parent);
    ~PrivateFolder();

    PrivateFolder(const PrivateFolder &) = delete;
    PrivateFolder &operator=(const PrivateFolder &) = delete;

    // Empty when the folder couldn't be made.
    QString path() const { return m_path; }

private:
    void removeLeftovers(const QString &parent) const;

    QString m_path;
    // Says that somebody still uses the folder.
    std::unique_ptr<QLockFile> m_lock;
};

} // namespace wakaba
