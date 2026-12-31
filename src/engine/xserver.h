// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>

#include <xcb/xcb.h>

#include <memory>

namespace wakaba::xserver {

struct Disconnect
{
    void operator()(xcb_connection_t *connection) const { xcb_disconnect(connection); }
};

using Connection = std::unique_ptr<xcb_connection_t, Disconnect>;

struct Answer
{
    // None when the server isn't there, refuses, or says nothing for too long.
    Connection connection;
    // The one that the name of the display asks for.
    int screen = 0;
};

// XCB itself waits without an end for a server that takes the connection and says nothing.
Answer connectTo(const QByteArray &display);

} // namespace wakaba::xserver
