// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "onlyprogram.h"

#include <QDataStream>
#include <QDir>
#include <QLockFile>
#include <QPointer>
#include <QScopeGuard>

#include <algorithm>
#include <utility>

namespace wakaba {

using namespace std::chrono_literals;

namespace {

// Changes when the messages do. Another version is treated like one that doesn't answer.
constexpr quint32 messageMark = 0x57414b34;
constexpr qsizetype longestMessage =
        StartRequest::longestText + StartRequest::longestActivation + 4 * StartRequest::longestPlace;

// The answers: that it is understood, that it is done, and that there is no such place.
constexpr char here = 'h';
constexpr char done = 'd';
constexpr char unknownPlace = 'u';

// Whoever calls says at once what they want.
constexpr auto callerPatience = 5s;
constexpr auto pause = 50ms;

} // namespace

QByteArray packed(const StartRequest &request)
{
    QByteArray message;
    QDataStream stream(&message, QIODevice::WriteOnly);
    stream.setVersion(QDataStream::Qt_6_5);
    stream << messageMark << request.text.toUtf8() << request.activation << request.started
           << request.notAnAddress << request.place.toUtf8() << request.newWindow;
    return message;
}

std::optional<StartRequest> takeRequest(QIODevice &device)
{
    QDataStream stream(&device);
    stream.setVersion(QDataStream::Qt_6_5);
    stream.startTransaction();
    quint32 mark = 0;
    QByteArray text;
    QByteArray activation;
    qint64 started = 0;
    bool notAnAddress = false;
    QByteArray place;
    bool newWindow = false;
    stream >> mark;
    if (mark == messageMark)
        stream >> text >> activation >> started >> notAnAddress >> place >> newWindow;
    if (mark != messageMark || text.size() > StartRequest::longestText
        || activation.size() > StartRequest::longestActivation
        || place.size() > StartRequest::longestPlace) {
        stream.rollbackTransaction();
        return std::nullopt;
    }
    if (!stream.commitTransaction())
        return std::nullopt;
    return StartRequest{QString::fromUtf8(text), activation,
                        started,                 notAnAddress,
                        QString::fromUtf8(place), newWindow};
}

OnlyProgram::OnlyProgram(const QString &folder, const QString &name, QObject *parent)
    : QObject(parent)
{
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    // Many links can come while the program is still starting.
    m_server.setListenBacklogSize(1000);
    m_server.setMaxPendingConnections(1000);
    connect(&m_server, &QLocalServer::newConnection, this, &OnlyProgram::welcome);
    if (folder.isEmpty())
        return;
    m_address = QDir(folder).filePath(name);
    m_lock = std::make_unique<QLockFile>(m_address + QStringLiteral(".lock"));
    // However long the program runs, it is still the one.
    m_lock->setStaleLockTime(0);
}

OnlyProgram::~OnlyProgram()
{
    leave();
}

bool OnlyProgram::claim()
{
    if (!m_lock || m_lock->isLocked())
        return true;
    if (!m_lock->tryLock(0))
        return m_lock->error() != QLockFile::LockFailedError;
    // From one that ended badly.
    QLocalServer::removeServer(m_address);
    // Better two programs than one that nobody can reach and that keeps all others out.
    if (!m_server.listen(m_address))
        m_lock->unlock();
    return true;
}

void OnlyProgram::serve(Open open)
{
    m_open = std::move(open);
    goOn();
}

void OnlyProgram::welcome()
{
    while (QLocalSocket *socket = m_server.nextPendingConnection()) {
        m_callers.append({.number = ++m_lastNumber, .socket = socket});
        socket->setReadBufferSize(longestMessage);
        connect(socket, &QLocalSocket::readyRead, this, [this, socket] { read(socket); });
        connect(socket, &QLocalSocket::disconnected, this, [this, socket] { remove(socket); });
        // One that says nothing would keep the others waiting.
        QTimer::singleShot(callerPatience, socket, [this, socket] {
            for (const Caller &caller : std::as_const(m_callers)) {
                if (caller.socket == socket && !caller.request) {
                    remove(socket);
                    return;
                }
            }
        });
        read(socket);
    }
}

void OnlyProgram::read(QLocalSocket *socket)
{
    const auto caller = std::find_if(m_callers.begin(), m_callers.end(),
                                     [=](const Caller &one) { return one.socket == socket; });
    if (caller == m_callers.end() || caller->request)
        return;
    caller->request = takeRequest(*socket);
    if (!caller->request)
        return;
    // Only now: one that doesn't understand the other is as good as silent.
    socket->write(&here, 1);
    socket->flush();
    goOn();
}

void OnlyProgram::remove(const QLocalSocket *socket)
{
    for (qsizetype i = 0; i < m_callers.size(); ++i) {
        if (m_callers.at(i).socket != socket)
            continue;
        QLocalSocket *removed = m_callers.takeAt(i).socket;
        removed->disconnect(this);
        removed->disconnectFromServer();
        removed->deleteLater();
        break;
    }
    goOn();
}

void OnlyProgram::ask(const StartRequest &request, Answered answered)
{
    if (m_left) {
        answered(std::nullopt);
        return;
    }
    m_callers.append(
            {.number = ++m_lastNumber, .answered = std::move(answered), .request = request});
    goOn();
}

void OnlyProgram::answer(const Caller &caller, Answer answer)
{
    if (caller.answered) {
        caller.answered(answer);
        return;
    }
    caller.socket->write(answer == Answer::Done ? &done : &unknownPlace, 1);
    caller.socket->flush();
    caller.socket->disconnectFromServer();
    caller.socket->deleteLater();
}

void OnlyProgram::goOn()
{
    // Opening something can lead back here.
    if (!m_open || std::exchange(m_serving, true))
        return;
    const auto served = qScopeGuard([this] { m_serving = false; });
    while (m_open && !m_callers.isEmpty() && m_callers.first().request) {
        const qint64 number = m_callers.first().number;
        const Answer given = m_open(*m_callers.first().request);
        if (given == Answer::Later)
            return;
        // Meanwhile somebody may have gone away.
        const auto caller =
                std::find_if(m_callers.begin(), m_callers.end(),
                             [=](const Caller &one) { return one.number == number; });
        if (caller == m_callers.end())
            continue;
        const Caller next = *caller;
        m_callers.erase(caller);
        if (next.socket)
            next.socket->disconnect(this);
        answer(next, given);
    }
}

void OnlyProgram::leave()
{
    m_left = true;
    m_open = nullptr;
    m_server.close();
    const auto callers = std::exchange(m_callers, {});
    for (const Caller &caller : callers) {
        if (caller.answered) {
            caller.answered(std::nullopt);
            continue;
        }
        caller.socket->disconnect(this);
        caller.socket->abort();
        caller.socket->deleteLater();
    }
}

HandingOver::HandingOver(OnlyProgram &program, const StartRequest &request,
                         std::chrono::milliseconds patience, QObject *parent)
    : QObject(parent), m_program(program), m_message(packed(request))
{
    m_patience.setSingleShot(true);
    m_patience.setInterval(patience);
    m_again.setSingleShot(true);
    m_again.setInterval(pause);
    connect(&m_patience, &QTimer::timeout, this, &HandingOver::unanswered);
    connect(&m_again, &QTimer::timeout, this, &HandingOver::attempt);
    connect(&m_socket, &QLocalSocket::connected, this, [this] { m_socket.write(m_message); });
    connect(&m_socket, &QLocalSocket::readyRead, this, &HandingOver::read);
    connect(&m_socket, &QLocalSocket::disconnected, this, &HandingOver::lost);
    connect(&m_socket, &QLocalSocket::errorOccurred, this, &HandingOver::lost);
}

HandingOver::~HandingOver()
{
    // A socket that is still connected says at its end that it isn't any more. Nothing of this
    // is there then to hear it.
    m_socket.disconnect(this);
    m_socket.abort();
}

void HandingOver::start()
{
    m_patience.start();
    attempt();
}

void HandingOver::attempt()
{
    if (m_done)
        return;
    if (m_program.claim()) {
        m_done = true;
        m_patience.stop();
        emit ownTurn();
        return;
    }
    m_socket.connectToServer(m_program.address());
}

void HandingOver::read()
{
    // It is there, and may only have to wait for an answer of the kid itself.
    m_patience.stop();
    const QByteArray answers = m_socket.readAll();
    const bool isDone = answers.contains(done);
    if (m_done || (!isDone && !answers.contains(unknownPlace)))
        return;
    m_done = true;
    m_socket.disconnectFromServer();
    if (isDone)
        emit taken();
    else
        emit refused();
}

// It is ending, or not ready yet. Nothing was done with the request.
void HandingOver::lost()
{
    if (m_done || m_again.isActive())
        return;
    m_socket.abort();
    if (!m_patience.isActive())
        m_patience.start();
    m_again.start();
}

} // namespace wakaba
