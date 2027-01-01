// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QList>
#include <QLocalServer>
#include <QLocalSocket>
#include <QObject>
#include <QString>
#include <QTimer>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>

class QIODevice;
class QLockFile;

namespace wakaba {

// What somebody wants who starts Wakaba.
struct StartRequest
{
    // The address as it was given. Without one it is a new window.
    QString text = {};
    // With this the desktop lets a window come to the front.
    QByteArray activation = {};
    // When the program was started; see platform::startMoment().
    qint64 started = 0;
    // Whether the text is known to be no address. It may be shortened then, and must not be taken
    // for one because of that.
    bool notAnAddress = false;
    // The id of the place where to open it; see Place. Without one it is where the kid is.
    QString place = {};
    // In a window of its own.
    bool newWindow = false;

    bool operator==(const StartRequest &) const = default;

    // No argument of a program can be longer on Linux, so nothing is ever cut off.
    static constexpr qsizetype longestText = 128 * 1024;
    static constexpr qsizetype longestActivation = 1024;
    static constexpr qsizetype longestPlace = 64;
};

// What becomes of a request.
enum class Answer {
    Done,
    // Not now; it is asked for again.
    Later,
    // There is no such place, perhaps not any more. Nothing was opened.
    UnknownPlace,
};

// What the one who takes a request says about it, each with one letter.
namespace reply {
// It is understood, and will be opened if nothing goes wrong.
inline constexpr char here = 'h';
inline constexpr char done = 'd';
inline constexpr char unknownPlace = 'u';
} // namespace reply

// How a request travels.
QByteArray packed(const StartRequest &request);
// Takes one that is complete from the device, and leaves it alone otherwise.
std::optional<StartRequest> takeRequest(QIODevice &device);

// Sees to it that there is one Wakaba for each session of the user: the first one that claims
// that is it until it ends, however it ends. Others can hand their request to it. That goes
// from process to process and is written down nowhere.
class OnlyProgram : public QObject
{
    Q_OBJECT

public:
    // Of the running programs with the same folder and name there is only one. Nobody but the
    // user may be able to reach the folder. Without one every program is on its own.
    OnlyProgram(const QString &folder, const QString &name, QObject *parent = nullptr);
    ~OnlyProgram() override;

    // Whether it is this one from now on. If so, others wait for an answer until serve().
    bool claim();
    // Where the one that is it can be reached.
    QString address() const { return m_address; }

    // Does what a request asks for. After Later, goOn() has to follow.
    using Open = std::function<Answer(const StartRequest &)>;
    // Whoever came first is served first.
    void serve(Open open);
    // The same for somebody who reached this program in another way, in the same line. Nothing
    // is the answer when this program ends without having done it.
    using Answered = std::function<void(std::optional<Answer>)>;
    void ask(const StartRequest &request, Answered answered);
    // Tries again what was not possible before.
    void goOn();
    // This program is ending. Those who were not served yet, and all who come now, wait for
    // that and then try to be the one themselves.
    void leave();

private:
    struct Caller
    {
        qint64 number = 0;
        // Either of them.
        QLocalSocket *socket = nullptr;
        Answered answered = {};
        // Once it has arrived.
        std::optional<StartRequest> request = {};
    };

    void welcome();
    void read(QLocalSocket *socket);
    void remove(const QLocalSocket *socket);
    static void answer(const Caller &caller, Answer answer);

    std::unique_ptr<QLockFile> m_lock;
    QString m_address;
    QLocalServer m_server;
    // In the order in which they came.
    QList<Caller> m_callers;
    Open m_open;
    qint64 m_lastNumber = 0;
    bool m_serving = false;
    bool m_left = false;
};

// Gives a request to the program that runs already. If that ends instead of taking it, this
// one takes its place.
class HandingOver : public QObject
{
    Q_OBJECT

public:
    HandingOver(OnlyProgram &program, const StartRequest &request,
                std::chrono::milliseconds patience, QObject *parent = nullptr);
    ~HandingOver() override;

    void start();

signals:
    // The other one has done it.
    void taken();
    // The other one knows no such place.
    void refused();
    // There is no other one any more, and the program has claimed to be it.
    void ownTurn();
    // The other one has been silent for longer than the patience. This goes on trying.
    void unanswered();

private:
    void attempt();
    void read();
    void lost();

    OnlyProgram &m_program;
    const QByteArray m_message;
    QLocalSocket m_socket;
    QTimer m_patience;
    QTimer m_again;
    bool m_done = false;
};

} // namespace wakaba
