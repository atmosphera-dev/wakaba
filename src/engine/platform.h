// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QProcessEnvironment>

#include <optional>
#include <vector>

// Everything that differs between operating systems. Each system has its own
// platform_<name>.cpp.
namespace wakaba::platform {

enum class KeySide {
    None,
    Left,
    Right,
};

// The windowing system the engine talks to. Nothing it draws is shown there.
QByteArray displayBackend(const QProcessEnvironment &environment);

// To be called before the application object is made. Stops graphics drivers
// from storing compiled shaders in the user's cache directory, keeps Qt's event
// loop apart from the one the engine expects, and chooses how Qt reaches the
// clipboard.
void prepareProcess();

// Where the engine and Qt put temporary files from now on.
void setTemporaryFolder(const QString &path);

// Handles what the system sent to the engine, like another program asking for
// copied text. Does not wait.
void handleEngineEvents();

// Where these events arrive, as file descriptors that can be read then. Complete
// once the engine is initialized.
std::vector<int> engineEventSources();

// The Windows key code of the character key at this place on a US keyboard.
std::optional<int> windowsKeyCodeAt(quint32 nativeScanCode);

// Which one of a pair of modifier keys this is.
KeySide keySide(quint32 nativeScanCode);

} // namespace wakaba::platform
