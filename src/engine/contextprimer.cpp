// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "contextprimer.h"

#include "openpages.h"

#include "include/cef_client.h"

#include <QEventLoop>

#include <utility>

namespace wakaba {
namespace {

// CEF has one process lifetime. These native-only browsers are never entered
// into the engine/profile's user-page registry.
OpenPages &primers()
{
    static OpenPages pages;
    return pages;
}

} // namespace

class ContextPrimer::Client : public CefClient, public CefLifeSpanHandler, public CefRenderHandler
{
public:
    ~Client() override
    {
        // A profile can cancel native creation before OnAfterCreated. The last
        // native reference, not the context owner, retires that reservation.
        if (m_pending)
            QMetaObject::invokeMethod(&primers(), &OpenPages::notCreated, Qt::QueuedConnection);
    }

    CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
    CefRefPtr<CefRenderHandler> GetRenderHandler() override { return this; }

    void creating()
    {
        m_pending = true;
        primers().creating();
    }

    void notCreated()
    {
        m_pending = false;
        primers().notCreated();
    }

    void finish()
    {
        m_finished = true;
        if (m_browser)
            closeAtOnce(m_browser);
    }

    void OnAfterCreated(CefRefPtr<CefBrowser> browser) override
    {
        m_pending = false;
        m_browser = browser;
        primers().created(browser);
        // No native window exists and paint is discarded. Native hidden-state
        // also suppresses startup work needed by the local-data provider, so
        // keep this offscreen renderer active until initialization completes.
        browser->GetHost()->WasHidden(false);
        browser->GetHost()->SetAccessibilityState(STATE_DISABLED);
        browser->GetHost()->SetAudioMuted(true);
        if (m_finished)
            closeAtOnce(browser);
    }

    void OnBeforeClose(CefRefPtr<CefBrowser> browser) override
    {
        m_browser = nullptr;
        primers().closed(browser);
    }

    void GetViewRect(CefRefPtr<CefBrowser>, CefRect &rect) override { rect = CefRect(0, 0, 1, 1); }
    void OnPaint(CefRefPtr<CefBrowser>, PaintElementType, const RectList &, const void *, int,
                 int) override
    {
    }

private:
    bool m_pending = false;
    bool m_finished = false;
    CefRefPtr<CefBrowser> m_browser;
    IMPLEMENT_REFCOUNTING(Client);
};

ContextPrimer::ContextPrimer(CefRefPtr<CefRequestContext> context)
    : m_client(new Client), m_context(std::move(context))
{
}

ContextPrimer::~ContextPrimer()
{
    m_client->finish();
}

bool ContextPrimer::start()
{
    CefWindowInfo window;
    window.SetAsWindowless(0);
    CefBrowserSettings settings;
    m_client->creating();
    if (CefBrowserHost::CreateBrowser(window, m_client, "about:blank", settings, nullptr,
                                      m_context))
        return true;
    m_client->notCreated();
    return false;
}

void finishContextPrimers()
{
    if (primers().isEmpty())
        return;
    QEventLoop closing;
    QObject::connect(&primers(), &OpenPages::allClosed, &closing, &QEventLoop::quit);
    primers().closeNow();
    closing.exec();
}

} // namespace wakaba
