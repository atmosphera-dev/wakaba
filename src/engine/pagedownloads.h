// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "downloadlist.h"
#include "saveproblem.h"

#include "include/cef_download_handler.h"
#include "include/cef_request_context.h"

#include <QPointer>
#include <QString>

#include <map>
#include <memory>

namespace wakaba {

// What to tell the user when Alloy ends a download for this reason.
SaveProblem saveProblem(cef_download_interrupt_reason_t reason);

// Alloy before 0.3.5 could refuse a site several downloads without asking, and stored that in
// the profile. Wakaba never refuses them this way, so what is found is always such an old one.
void forgetOldRefusal(CefRefPtr<CefRequestContext> context, const CefString &address);

// The downloads that began in one page: passes them on to the list of its window, saves
// them where the user wants, and cleans up when they end badly.
//
// Alloy stops telling about a download when its page is closed. So a page has to stay open,
// out of sight, while it is needed here.
class PageDownloads
{
public:
    // Without a list, every download is refused.
    void setList(DownloadList *list);
    bool canAsk() const;
    // The user went somewhere, so what they said about asking doesn't count any more.
    void startOver();

    // For CefDownloadHandler.
    bool begin(CefRefPtr<CefDownloadItem> item, const QString &suggestedName,
               CefRefPtr<CefBeforeDownloadCallback> answer);
    void update(CefRefPtr<CefDownloadItem> item, CefRefPtr<CefDownloadItemCallback> control);

    // Whether the page is still needed for a download that goes on.
    bool needPage() const;
    // The user closes the page: what they were not asked about yet is cancelled, also what
    // Alloy only tells about later.
    void closeForNew();
    // The page is gone, and with it what is left.
    void pageGone();

private:
    struct Transfer;

    std::map<uint32_t, std::shared_ptr<Transfer>> m_transfers;
    QPointer<DownloadList> m_list;
    std::shared_ptr<DownloadList::Source> m_source = std::make_shared<DownloadList::Source>();
    bool m_closedForNew = false;
};

} // namespace wakaba
