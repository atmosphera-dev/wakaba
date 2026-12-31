// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "onlyprogram.h"

#include <QLocalSocket>
#include <QObject>
#include <QProcessEnvironment>

#include <optional>

namespace wakaba {

// The only argument of a Wakaba that is started by another one. What it is to open comes through
// a socket that only the two have: nobody can read it in a list of the running programs.
inline constexpr char handedRequestOption[] = "--handed-request";

// Starts Wakaba with a request. The environment should be the one that this program was started
// with.
class WakabaStart : public QObject
{
    Q_OBJECT

public:
    WakabaStart(const StartRequest &request, const QProcessEnvironment &environment,
                QObject *parent = nullptr);
    ~WakabaStart() override;

    // For a program that is ending, so that the new one waits for it: whether that has the
    // request now. If not, it never opens it.
    bool waitUntilTaken();

signals:
    // Once: what became of it. Nothing when Wakaba couldn't be started or ended before it had
    // opened anything; it doesn't do so later either. Not before the event loop runs.
    void answered(std::optional<wakaba::Answer> answer);

private:
    void read();
    void end(std::optional<Answer> answer);

    QLocalSocket m_socket;
    bool m_isTaken = false;
    bool m_hasEnded = false;
};

// The other side, in the Wakaba that was started.
class HandedRequest
{
public:
    // Takes over the end of the socket that this process was started with.
    HandedRequest();
    ~HandedRequest();
    Q_DISABLE_COPY_MOVE(HandedRequest)

    // Nothing when none comes, or when the other one doesn't want it opened any more.
    std::optional<StartRequest> take();
    // Without an answer the other one learns at the end of this object that nothing was opened.
    void answer(Answer answer);

private:
    int m_socket = -1;
};

} // namespace wakaba
