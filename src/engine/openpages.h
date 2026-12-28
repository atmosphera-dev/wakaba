// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "include/cef_browser.h"

#include <QObject>

#include <functional>
#include <utility>
#include <vector>

namespace wakaba {

// Closes a page without asking it, and also when it was asked before and doesn't answer.
void closeAtOnce(const CefRefPtr<CefBrowser> &browser);

// The pages Alloy still has open. Closing one takes a while, and Alloy can only
// be shut down when all are gone.
class OpenPages : public QObject
{
    Q_OBJECT

public:
    explicit OpenPages(std::function<void(const CefRefPtr<CefBrowser> &)> close = closeAtOnce)
        : m_close(std::move(close))
    {
    }

    bool isEmpty() const;

    // A page counts from the moment it was asked for.
    void creating();
    void notCreated();
    void created(CefRefPtr<CefBrowser> browser);
    void closed(CefRefPtr<CefBrowser> browser);

    // Closes without asking the pages, also those that are only kept for a download.
    void closeNow();
    bool isClosingNow() const { return m_closingNow; }

signals:
    void allClosed();

private:
    void announceWhenEmpty();

    const std::function<void(const CefRefPtr<CefBrowser> &)> m_close;
    int m_creating = 0;
    bool m_closingNow = false;
    std::vector<CefRefPtr<CefBrowser>> m_browsers;
};

} // namespace wakaba
