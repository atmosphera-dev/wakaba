// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QProcessEnvironment>
#include <QStringList>

#include <functional>
#include <optional>
#include <vector>

class QObject;

// Everything that differs between operating systems. Each system has its own
// platform_<name>.cpp.
namespace wakaba::platform {

enum class KeySide {
    None,
    Left,
    Right,
};

// The windowing system the engine talks to. Nothing it draws is shown there. It is none when
// the one that is named doesn't answer: then only the clipboard is missing.
QByteArray displayBackend(const QProcessEnvironment &environment);

// Whether a program that is started with this environment can show a window. The one of the
// session's bus doesn't name a screen on every desktop.
bool namesScreen(const QProcessEnvironment &environment);

// A folder for this user alone and only until the computer is turned off, for what several
// programs of the user need to find each other. Empty when there is none.
QString runtimeFolder();

// Tells the screens apart on which this user may be working at the same time: which one this
// is, given the name of Qt's platform. Never empty, and fit for a file name.
QString desktopName(const QProcessEnvironment &environment, const QString &platform);

// When this process began, for putting several of them in order: they don't get ready in the
// order in which they were started. Zero when that isn't known.
qint64 startMoment();
// The same for now.
qint64 presentMoment();

// What the program got from the one that started it, so that the desktop lets its window come
// to the front. Empty when there is nothing like that.
QByteArray activation();
// Used up by the next window that comes to the front. Every program that is started meanwhile
// gets it as well, so it should not stay for longer.
void setActivation(const QByteArray &activation);

// The environment for a program that this one starts, without what was only for this one.
QProcessEnvironment environmentForOthers();

// What the program was given at its start lies where the system shows it: the arguments to every
// user of the computer, the environment to all programs of this user. This takes the arguments
// and the activation from there and overwrites them at once, so it comes before all that needs
// time. Whoever needs them gets copies, which the system doesn't show.
class StartArguments
{
public:
    StartArguments(int argc, char **argv);
    ~StartArguments() { wipe(); }
    Q_DISABLE_COPY_MOVE(StartArguments)

    // For Qt, which takes its own options out of them. It goes on using both, so this object has
    // to outlive the application.
    int &count() { return m_count; }
    char **list() { return m_list.data(); }

    // Overwrites the copies, too. Only the name of the program stays, and the environment has no
    // activation any more.
    void wipe();

private:
    std::vector<char> m_copies;
    std::vector<char *> m_list;
    int m_count = 0;
};

// To be called before the application object is made. Keeps the system from storing
// the memory of this process and its children after a crash. Stops graphics drivers
// from storing compiled shaders in the user's cache directory, keeps Qt's event
// loop apart from the one the engine expects, and chooses how Qt reaches the
// clipboard. Forgets settings of the program that started this one with which no window
// would be seen.
void prepareProcess();

// Calls asked, once, when the system tells the program to end, as at the end of the user's
// session. As long as context exists; afterwards the program is ending anyway.
void whenAskedToEnd(QObject *context, const std::function<void()> &asked);
// Whether that has happened, also when nothing was called yet because the program is busy.
bool isAskedToEnd();

// The same signals reach the engine's processes. They have to stay until the program has
// saved everything, and end with it.
void leaveEndToProgram();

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

// The dialogs in which the desktop itself asks for files, for this program. Empty when it
// has none, or none is open.
QStringList fileRequests();

// Closes them. Nobody is told an answer.
void closeFileRequests(const QStringList &requests);

// Which one of a pair of modifier keys this is.
KeySide keySide(quint32 nativeScanCode);

} // namespace wakaba::platform
