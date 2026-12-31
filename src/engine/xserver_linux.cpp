// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "xserver.h"

#include <chrono>
#include <future>
#include <thread>
#include <utility>

namespace wakaba::xserver {

using namespace std::chrono_literals;

namespace {

// Some desktops start the X server only when somebody connects to it.
constexpr auto patience = 3s;

} // namespace

Answer connectTo(const QByteArray &display)
{
    std::promise<Answer> promise;
    std::future<Answer> coming = promise.get_future();
    // Nothing can call it off. An answer that comes too late is dropped with its connection.
    std::thread([display, promise = std::move(promise)]() mutable {
        Answer answer;
        answer.connection.reset(xcb_connect(display.constData(), &answer.screen));
        if (xcb_connection_has_error(answer.connection.get()))
            answer.connection.reset();
        promise.set_value(std::move(answer));
    }).detach();
    return coming.wait_for(patience) == std::future_status::ready ? coming.get() : Answer{};
}

} // namespace wakaba::xserver
