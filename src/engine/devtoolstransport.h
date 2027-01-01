// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "historywalk.h"
#include "protocoltransport.h"
#include "scriptwatch.h"

#include "include/cef_browser.h"
#include "include/cef_registration.h"

namespace wakaba {

// Carries DevTools messages inside this process: there is no port, and nothing
// is ever written down.
class DevToolsTransport : public ProtocolTransport
{
public:
    DevToolsTransport();
    ~DevToolsTransport() override;

    // Connects to a page. What is sent before that, or after disconnect(), is lost.
    void connect(CefRefPtr<CefBrowser> browser);
    void disconnect();

    void send(const QByteArray &json) override;

    // The messages of these don't get to the receiver.
    ScriptWatch *scripts() { return &m_scripts; }
    HistoryWalk *history() { return &m_history; }

private:
    void onMessage(const QByteArray &json);

    class Observer;

    CefRefPtr<Observer> m_observer;
    CefRefPtr<CefBrowser> m_browser;
    CefRefPtr<CefRegistration> m_registration;
    ScriptWatch m_scripts;
    HistoryWalk m_history;
};

} // namespace wakaba
