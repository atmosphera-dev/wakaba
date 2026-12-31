// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "startwakaba.h"

#include "platform.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QProcess>

#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <utility>

namespace wakaba {

using namespace std::chrono_literals;

namespace {

// The new program does nothing before it takes the request, but has to be loaded.
constexpr auto patience = 10s;

bool startDetached(const QProcessEnvironment &environment, int socket)
{
    QProcess wakaba;
    wakaba.setProgram(QCoreApplication::applicationFilePath());
    wakaba.setArguments({QString::fromLatin1(handedRequestOption)});
    wakaba.setProcessEnvironment(environment);
    wakaba.setStandardOutputFile(QProcess::nullDevice());
    wakaba.setStandardErrorFile(QProcess::nullDevice());
    // The only one of our files that the new process gets, whatever else is started meanwhile.
    wakaba.setChildProcessModifier([socket] { dup2(socket, STDIN_FILENO); });
    return wakaba.startDetached();
}

} // namespace

WakabaStart::WakabaStart(const StartRequest &request, const QProcessEnvironment &environment,
                         QObject *parent)
    : QObject(parent)
{
    connect(&m_socket, &QLocalSocket::readyRead, this, &WakabaStart::read);
    connect(&m_socket, &QLocalSocket::disconnected, this, [this] {
        read();
        end({});
    });
    int ends[2] = {-1, -1};
    // Without a screen it would start and end without a window, and whoever asked would think
    // that all is well.
    if (platform::namesScreen(environment)
        && socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, ends) == 0) {
        const bool isStarted = startDetached(environment, ends[1]);
        close(ends[1]);
        if (isStarted && m_socket.setSocketDescriptor(ends[0])) {
            m_socket.write(packed(request));
            return;
        }
        close(ends[0]);
    }
    QMetaObject::invokeMethod(this, [this] { end({}); }, Qt::QueuedConnection);
}

WakabaStart::~WakabaStart()
{
    m_socket.disconnect(this);
}

void WakabaStart::read()
{
    const QByteArray replies = m_socket.readAll();
    m_isTaken = m_isTaken || replies.contains(reply::here);
    if (replies.contains(reply::done))
        end(Answer::Done);
    else if (replies.contains(reply::unknownPlace))
        end(Answer::UnknownPlace);
}

void WakabaStart::end(std::optional<Answer> answer)
{
    if (!std::exchange(m_hasEnded, true))
        emit answered(answer);
}

bool WakabaStart::waitUntilTaken()
{
    const QDeadlineTimer deadline(patience);
    while (!m_isTaken && m_socket.state() == QLocalSocket::ConnectedState
           && !deadline.hasExpired()) {
        if (!m_socket.waitForReadyRead(int(deadline.remainingTime())))
            break;
    }
    if (m_isTaken || !m_socket.isValid())
        return m_isTaken;
    // From here on the new program can't say any more that it has the request, and lets go of
    // it. What it has said until now counts.
    const int socket = int(m_socket.socketDescriptor());
    shutdown(socket, SHUT_RDWR);
    char replies[8];
    const ssize_t length = recv(socket, replies, sizeof replies, MSG_DONTWAIT);
    m_isTaken = length > 0 && QByteArrayView(replies, length).contains(reply::here);
    return m_isTaken;
}

HandedRequest::HandedRequest() : m_socket(fcntl(STDIN_FILENO, F_DUPFD_CLOEXEC, 3))
{
    // The processes of the engine get what this one has there.
    if (const int nothing = open("/dev/null", O_RDONLY | O_CLOEXEC); nothing >= 0) {
        dup2(nothing, STDIN_FILENO);
        close(nothing);
    }
}

HandedRequest::~HandedRequest()
{
    if (m_socket >= 0)
        close(m_socket);
}

std::optional<StartRequest> HandedRequest::take()
{
    QByteArray message;
    const QDeadlineTimer deadline(patience);
    for (;;) {
        QBuffer buffer(&message);
        buffer.open(QIODevice::ReadOnly);
        if (auto request = takeRequest(buffer)) {
            // Fails when the other one has given up.
            if (send(m_socket, &reply::here, 1, MSG_NOSIGNAL) != 1)
                return std::nullopt;
            return request;
        }
        pollfd waiting{m_socket, POLLIN, 0};
        if (poll(&waiting, 1, int(deadline.remainingTime())) <= 0)
            return std::nullopt;
        char part[4096];
        const ssize_t length = recv(m_socket, part, sizeof part, 0);
        if (length <= 0)
            return std::nullopt;
        message.append(part, length);
    }
}

void HandedRequest::answer(Answer answer)
{
    const char *letter = answer == Answer::UnknownPlace ? &reply::unknownPlace : &reply::done;
    // Nobody may be there any more.
    (void)send(m_socket, letter, 1, MSG_NOSIGNAL);
}

} // namespace wakaba
