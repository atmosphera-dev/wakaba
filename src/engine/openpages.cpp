// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "openpages.h"

#include <algorithm>

namespace wakaba {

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
}

void OpenPages::created(CefRefPtr<CefBrowser> browser)
{
    --m_creating;
    m_browsers.push_back(browser);
}

void OpenPages::closed(CefRefPtr<CefBrowser> browser)
{
    std::erase_if(m_browsers, [&](const auto &open) { return open->IsSame(browser); });
    if (isEmpty())
        emit allClosed();
}

void OpenPages::closeNow()
{
    const auto browsers = m_browsers;
    for (const auto &browser : browsers)
        browser->GetHost()->CloseBrowser(true);
}

} // namespace wakaba
