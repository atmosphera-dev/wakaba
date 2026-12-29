// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

#include <utility>

namespace wakaba {

// One page-consent round, including at most one repeated native question.
// CEF has ended a restarted consent navigation without a dialog, an admission
// reply or a load-error callback. Its cause is unknown. That is an interruption,
// never permission: retry once, then refuse the round.
class PageCloseQuestion
{
public:
    enum class End { None, Retry, Refuse };

    void begin(const QString &request)
    {
        cancel();
        m_request = request;
        m_asking = true;
        m_retries = 0;
    }

    void cancel()
    {
        ++m_serial;
        finish();
    }

    void finish()
    {
        m_asking = false;
        m_answered = false;
        m_loading = false;
        m_retryQueued = false;
    }

    // The page agreed. Whoever asked hears it a moment later.
    void answer()
    {
        finish();
        m_answered = true;
    }

    bool takeAnswer(quint64 serial) { return current(serial) && std::exchange(m_answered, false); }

    // Another document is there before the answer was heard. It wasn't asked, so the question
    // goes on with it. Only the document changes: one round still repeats at most once.
    bool moveToNextDocument()
    {
        if (!m_asking && !m_answered)
            return false;
        cancel();
        m_asking = true;
        return true;
    }

    bool asking() const { return m_asking; }
    quint64 serial() const { return m_serial; }
    QString request() const { return m_request; }
    bool current(quint64 serial) const { return m_serial == serial; }
    bool mayTimeOut() const { return m_asking && !m_retryQueued; }

    End loadingChanged(bool loading, bool hasQuestion)
    {
        if (!m_asking)
            return End::None;
        if (loading) {
            m_loading = true;
            return End::None;
        }
        if (!std::exchange(m_loading, false) || hasQuestion || m_retryQueued)
            return End::None;
        if (m_retries == 1) {
            cancel();
            return End::Refuse;
        }
        ++m_retries;
        m_retryQueued = true;
        return End::Retry;
    }

    bool takeRetry(quint64 serial)
    {
        if (!current(serial) || !m_asking || !m_retryQueued)
            return false;
        m_retryQueued = false;
        return true;
    }

private:
    QString m_request;
    quint64 m_serial = 0;
    int m_retries = 0;
    bool m_asking = false;
    bool m_answered = false;
    bool m_loading = false;
    bool m_retryQueued = false;
};

} // namespace wakaba
