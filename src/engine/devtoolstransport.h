// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "protocoltransport.h"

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

    // Ends the script that runs in the page, however busy it is. The page can go on
    // afterwards. Does nothing while the last order is still on its way.
    void endScript();
    // An order to the last page is void.
    void pageStarted() { m_endingScript = false; }

private:
    void onMessage(const QByteArray &json);

    class Observer;

    CefRefPtr<Observer> m_observer;
    CefRefPtr<CefBrowser> m_browser;
    CefRefPtr<CefRegistration> m_registration;
    // DevTools wants another number for each message. These are far from those of
    // ProtocolClient.
    int m_orders = 2000000000;
    bool m_endingScript = false;
};

} // namespace wakaba
