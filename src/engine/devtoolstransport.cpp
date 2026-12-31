// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "devtoolstransport.h"

#include "include/cef_devtools_message_observer.h"

namespace wakaba {

class DevToolsTransport::Observer : public CefDevToolsMessageObserver
{
public:
    explicit Observer(DevToolsTransport *owner) : m_owner(owner) { }

    // Alloy can keep the observer longer than the transport exists.
    void release() { m_owner = nullptr; }

    // True means that Alloy doesn't take the message apart once more.
    bool OnDevToolsMessage(CefRefPtr<CefBrowser>, const void *message, size_t size) override
    {
        // This may end the transport, so nothing is touched afterwards.
        if (m_owner)
            m_owner->onMessage(QByteArray(static_cast<const char *>(message), qsizetype(size)));
        return true;
    }

private:
    DevToolsTransport *m_owner;

    IMPLEMENT_REFCOUNTING(Observer);
};

DevToolsTransport::DevToolsTransport()
    : m_observer(new Observer(this)),
      m_scripts([this](const QByteArray &json) { send(json); }),
      m_history([this](const QByteArray &json) { send(json); })
{
}

DevToolsTransport::~DevToolsTransport()
{
    disconnect();
    m_observer->release();
}

void DevToolsTransport::connect(CefRefPtr<CefBrowser> browser)
{
    m_browser = browser;
    m_registration = browser->GetHost()->AddDevToolsMessageObserver(m_observer);
    m_scripts.connected();
}

void DevToolsTransport::disconnect()
{
    m_scripts.disconnected();
    m_history.cancel();
    m_registration = nullptr;
    m_browser = nullptr;
}

void DevToolsTransport::send(const QByteArray &json)
{
    if (m_browser)
        m_browser->GetHost()->SendDevToolsMessage(json.constData(), size_t(json.size()));
}

void DevToolsTransport::onMessage(const QByteArray &json)
{
    if (m_scripts.receive(json) || m_history.receive(json))
        return;
    // The receiver may end this transport, so nothing is touched afterwards.
    receive(json);
}

} // namespace wakaba
