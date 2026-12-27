// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "devtoolstransport.h"

#include "include/cef_devtools_message_observer.h"

#include <utility>

namespace wakaba {

using namespace Qt::StringLiterals;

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

DevToolsTransport::DevToolsTransport() : m_observer(new Observer(this)) { }

DevToolsTransport::~DevToolsTransport()
{
    disconnect();
    m_observer->release();
}

void DevToolsTransport::connect(CefRefPtr<CefBrowser> browser)
{
    m_browser = browser;
    m_registration = browser->GetHost()->AddDevToolsMessageObserver(m_observer);
}

void DevToolsTransport::disconnect()
{
    m_endingScript = false;
    m_registration = nullptr;
    m_browser = nullptr;
}

void DevToolsTransport::send(const QByteArray &json)
{
    if (m_browser)
        m_browser->GetHost()->SendDevToolsMessage(json.constData(), size_t(json.size()));
}

void DevToolsTransport::endScript()
{
    if (!m_browser || std::exchange(m_endingScript, true))
        return;
    send(R"({"id":%1,"method":"Runtime.terminateExecution"})"_ba.replace(
            "%1", QByteArray::number(++m_orders)));
}

void DevToolsTransport::onMessage(const QByteArray &json)
{
    // Answers start with their number.
    if (m_endingScript && json.startsWith("{\"id\":" + QByteArray::number(m_orders)))
        m_endingScript = false;
    // The receiver may end this transport, so nothing is touched afterwards.
    receive(json);
}

} // namespace wakaba
