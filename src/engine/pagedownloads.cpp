// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pagedownloads.h"

#include "savetarget.h"

#include <algorithm>
#include <optional>
#include <utility>
#include <vector>

namespace wakaba {

SaveProblem saveProblem(cef_download_interrupt_reason_t reason)
{
    switch (reason) {
    case CEF_DOWNLOAD_INTERRUPT_REASON_FILE_NO_SPACE:
        return SaveProblem::DiskFull;
    case CEF_DOWNLOAD_INTERRUPT_REASON_FILE_ACCESS_DENIED:
        return SaveProblem::NotAllowed;
    case CEF_DOWNLOAD_INTERRUPT_REASON_FILE_NAME_TOO_LONG:
        return SaveProblem::NameTooLong;
    case CEF_DOWNLOAD_INTERRUPT_REASON_FILE_TOO_LARGE:
        return SaveProblem::FileTooLarge;
    case CEF_DOWNLOAD_INTERRUPT_REASON_NETWORK_FAILED:
    case CEF_DOWNLOAD_INTERRUPT_REASON_NETWORK_TIMEOUT:
    case CEF_DOWNLOAD_INTERRUPT_REASON_NETWORK_DISCONNECTED:
    case CEF_DOWNLOAD_INTERRUPT_REASON_NETWORK_SERVER_DOWN:
    // Less arrived than the site promised.
    case CEF_DOWNLOAD_INTERRUPT_REASON_SERVER_CONTENT_LENGTH_MISMATCH:
        return SaveProblem::ConnectionLost;
    case CEF_DOWNLOAD_INTERRUPT_REASON_NETWORK_INVALID_REQUEST:
    case CEF_DOWNLOAD_INTERRUPT_REASON_SERVER_FAILED:
    case CEF_DOWNLOAD_INTERRUPT_REASON_SERVER_NO_RANGE:
    case CEF_DOWNLOAD_INTERRUPT_REASON_SERVER_BAD_CONTENT:
    case CEF_DOWNLOAD_INTERRUPT_REASON_SERVER_UNAUTHORIZED:
    case CEF_DOWNLOAD_INTERRUPT_REASON_SERVER_CERT_PROBLEM:
    case CEF_DOWNLOAD_INTERRUPT_REASON_SERVER_FORBIDDEN:
    case CEF_DOWNLOAD_INTERRUPT_REASON_SERVER_UNREACHABLE:
    case CEF_DOWNLOAD_INTERRUPT_REASON_SERVER_CROSS_ORIGIN_REDIRECT:
        return SaveProblem::SiteFailed;
    default:
        return SaveProblem::Other;
    }
}

void forgetOldRefusal(CefRefPtr<CefRequestContext> context, const CefString &address)
{
    constexpr auto several = CEF_CONTENT_SETTING_TYPE_AUTOMATIC_DOWNLOADS;
    if (context->GetContentSetting(address, address, several) == CEF_CONTENT_SETTING_VALUE_BLOCK)
        context->SetContentSetting(address, address, several, CEF_CONTENT_SETTING_VALUE_DEFAULT);
}

struct PageDownloads::Transfer
{
    DownloadList::Id id = 0;
    // Waits for the user's answer. Letting go of it cancels the download.
    CefRefPtr<CefBeforeDownloadCallback> answer;
    // Null until Alloy has told something about the download.
    CefRefPtr<CefDownloadItemCallback> control;
    // Removes the files unless they were finished.
    std::optional<SaveTarget> target;
    // Nobody waits for it anymore, but Alloy still has it.
    bool ending = false;

    std::variant<QString, SaveProblem> save(const QString &folder, const QString &name);
    void end();
};

std::variant<QString, SaveProblem> PageDownloads::Transfer::save(const QString &folder,
                                                                 const QString &name)
{
    auto created = SaveTarget::create(folder, name);
    if (const auto *problem = std::get_if<SaveProblem>(&created)) {
        end();
        return *problem;
    }
    target = std::move(std::get<SaveTarget>(created));
    std::exchange(answer, nullptr)->Continue(target->workingPath().toStdU16String(), false);
    return target->path();
}

void PageDownloads::Transfer::end()
{
    if (std::exchange(ending, true))
        return;
    answer = nullptr;
    // Without it, the next update ends the download.
    if (control)
        control->Cancel();
}

void PageDownloads::setList(DownloadList *list)
{
    m_list = list;
}

bool PageDownloads::canAsk() const
{
    return m_list && !m_closedForNew && !m_source->stopped;
}

void PageDownloads::startOver()
{
    m_source = std::make_shared<DownloadList::Source>();
}

bool PageDownloads::begin(CefRefPtr<CefDownloadItem> item, const QString &suggestedName,
                          CefRefPtr<CefBeforeDownloadCallback> answer)
{
    // Alloy asks a second time when it starts again after a problem.
    if (!canAsk() || m_transfers.contains(item->GetId()))
        return false;
    const auto transfer = std::make_shared<Transfer>();
    transfer->answer = answer;
    m_transfers[item->GetId()] = transfer;
    const qint64 size = item->GetTotalBytes();
    transfer->id = m_list->add({
            suggestedName,
            size > 0 ? size : -1,
            [transfer](const QString &folder, const QString &name) {
                return transfer->save(folder, name);
            },
            [transfer] { transfer->end(); },
            m_source,
    });
    return true;
}

void PageDownloads::update(CefRefPtr<CefDownloadItem> item,
                           CefRefPtr<CefDownloadItemCallback> control)
{
    const auto found = m_transfers.find(item->GetId());
    if (found == m_transfers.end())
        return;
    const auto transfer = found->second;
    transfer->control = control;

    const auto fail = [&](SaveProblem problem) {
        if (!std::exchange(transfer->ending, true) && m_list)
            m_list->setFailed(transfer->id, problem,
                              transfer->target ? transfer->target->retainedPath() : QString());
        transfer->answer = nullptr;
    };

    if (item->IsInProgress()) {
        // When the connection was lost, Alloy starts again by itself. If the site can't be
        // reached then, it never tells the end. So it is over at the first problem.
        const auto reason = item->GetInterruptReason();
        if (reason != CEF_DOWNLOAD_INTERRUPT_REASON_NONE)
            fail(saveProblem(reason));
        if (transfer->ending)
            control->Cancel();
        else if (m_list)
            m_list->setProgress(transfer->id, item->GetReceivedBytes(), item->GetTotalBytes());
        return;
    }

    // Nothing comes after this, also not after an interruption.
    m_transfers.erase(found);
    if (item->IsInterrupted()) {
        fail(saveProblem(item->GetInterruptReason()));
    } else if (!item->IsComplete() || !transfer->target) {
        fail(SaveProblem::Other);
    } else if (!transfer->ending && m_list) {
        transfer->ending = true;
        m_list->publish(transfer->id, std::move(*transfer->target));
    }
    transfer->target.reset();
    transfer->control = nullptr;
}

bool PageDownloads::needPage() const
{
    return !m_transfers.empty();
}

void PageDownloads::closeForNew()
{
    m_closedForNew = true;
    if (!m_list)
        return;
    std::vector<DownloadList::Id> waiting;
    for (const auto &[item, transfer] : m_transfers) {
        if (m_list->isWaiting(transfer->id))
            waiting.push_back(transfer->id);
    }
    for (const DownloadList::Id id : waiting)
        m_list->cancel(id);
}

void PageDownloads::pageGone()
{
    for (const auto &[item, transfer] : std::exchange(m_transfers, {})) {
        const bool wanted = !transfer->ending;
        transfer->end();
        transfer->target.reset();
        if (wanted && m_list)
            m_list->setFailed(transfer->id, SaveProblem::PageGone);
    }
}

} // namespace wakaba
