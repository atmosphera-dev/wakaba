// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "jsonfile.h"

#include <QList>
#include <QRect>
#include <QString>
#include <QUuid>

namespace wakaba {

enum class WindowKind {
    Profiles,
    Guest,
    NoProfile,
};

// What is remembered about an open window. This is stored unencrypted, so it
// must never say anything about what was browsed: no addresses, titles, tab
// counts or profile names.
struct WindowState
{
    WindowKind kind = WindowKind::NoProfile;
    QRect geometry;
    bool maximized = false;

    // For a profiles window only.
    QList<QUuid> profiles;
    // One of profiles, or null when none is selected.
    QUuid selectedProfile;

    bool operator==(const WindowState &) const = default;
};

bool isValidWindowState(const WindowState &window);

// The windows that were open, in a file.
class WindowLayout
{
public:
    enum class SaveResult {
        Saved,
        InvalidWindow,
        // The layout file is unreadable or invalid; see reset().
        FileNotUsable,
        WriteFailed,
    };

    // Reads the file at path.
    explicit WindowLayout(const QString &path);

    // Anything but Ok or Missing means that windows() is empty for that reason.
    JsonFileStatus fileStatus() const { return m_file.status(); }

    QList<WindowState> windows() const;
    SaveResult save(const QList<WindowState> &windows);

    // Replaces an unreadable or invalid file with an empty layout.
    bool reset();

private:
    JsonFile m_file;
};

} // namespace wakaba
