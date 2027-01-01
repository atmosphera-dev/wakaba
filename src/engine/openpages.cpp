// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "openpages.h"

#include "include/base/cef_callback.h"
#include "include/wrapper/cef_closure_task.h"

#include <algorithm>
#include <string>

namespace wakaba {

namespace {

void closeNowThatNothingRuns(CefRefPtr<CefBrowser> browser)
{
    if (!browser->IsValid())
        return;
    const auto host = browser->GetHost();
    host->CloseBrowser(true);
    if (!browser->IsValid())
        return;
    // Alloy asks a page only once whether it may be closed, and then waits even when it is
    // told not to. When another page took its place meanwhile, no answer comes. DevTools asks
    // the one that is there now. Each message needs a number of its own.
    static int number = 2100000000;
    const std::string order = R"({"id":)" + std::to_string(++number) + R"(,"method":"Page.close"})";
    host->SendDevToolsMessage(order.data(), order.size());
}

} // namespace

void closeAtOnce(const CefRefPtr<CefBrowser> &browser)
{
    // Not in the middle of something Alloy tells about the page, because it is gone then.
    CefPostTask(TID_UI, base::BindOnce(&closeNowThatNothingRuns, browser));
}

bool OpenPages::isEmpty() const
{
    return m_creating == 0 && m_browsers.empty();
}

void OpenPages::creating()
{
    ++m_creating;
}

void OpenPages::notCreated()
{
    --m_creating;
    announceWhenEmpty();
}

void OpenPages::created(CefRefPtr<CefBrowser> browser)
{
    --m_creating;
    m_browsers.push_back(browser);
    if (m_closingNow)
        m_close(browser);
}

void OpenPages::closed(CefRefPtr<CefBrowser> browser)
{
    std::erase_if(m_browsers, [&](const auto &open) { return open->IsSame(browser); });
    announceWhenEmpty();
}

void OpenPages::announceWhenEmpty()
{
    if (isEmpty()) {
        m_closingNow = false;
        emit allClosed();
    }
}

void OpenPages::closeNow()
{
    m_closingNow = !isEmpty();
    const auto browsers = m_browsers;
    for (const auto &browser : browsers)
        m_close(browser);
}

} // namespace wakaba
