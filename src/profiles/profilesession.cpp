// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profilesession.h"

#include <QPointer>

#include <utility>

namespace wakaba {

ProfileSession::ProfileSession(QString folder, ProfileBackend &backend, QObject *parent)
    : QObject(parent), m_folder(std::move(folder)), m_backend(backend)
{
}

ProfileSession::LockProgress ProfileSession::lockProgress() const
{
    if (m_state != State::Locking)
        return LockProgress::Done;
    return m_waitingForLock ? LockProgress::Working : LockProgress::Failed;
}

bool ProfileSession::create(Password password, std::function<void(bool ok)> created)
{
    return open(&ProfileBackend::create, std::move(password), std::move(created));
}

bool ProfileSession::unlock(Password password)
{
    return open(&ProfileBackend::unlock, std::move(password), {});
}

bool ProfileSession::lock(LockReason reason)
{
    if (m_state == State::Locked || m_waitingForLock)
        return false;
    const bool isRetry = m_state == State::Locking;
    m_waitingForLock = true;
    m_state = State::Locking;
    if (!isRetry)
        m_lockReason = reason;
    m_backend.lock(m_folder, expectAnswer(&ProfileSession::finishLocking));
    if (isRetry)
        emit lockProgressChanged();
    else
        emit stateChanged();
    return true;
}

bool ProfileSession::open(Open request, Password password, ProfileBackend::Answer opened)
{
    if (m_state != State::Locked || password.isEmpty())
        return false;
    m_state = State::Unlocking;
    (m_backend.*request)(m_folder, inOneSpelling(std::move(password)),
                         [self = QPointer(this), opened = std::move(opened),
                          answer = expectAnswer(&ProfileSession::finishOpening)](bool ok) {
                             answer(ok);
                             if (self && opened)
                                 opened(ok);
                         });
    emit stateChanged();
    return true;
}

ProfileBackend::Answer ProfileSession::expectAnswer(void (ProfileSession::*handle)(bool ok))
{
    return [self = QPointer(this), request = ++m_request, handle](bool ok) {
        if (!self || self->m_request != request)
            return;
        ++self->m_request;
        (self.data()->*handle)(ok);
    };
}

void ProfileSession::finishOpening(bool ok)
{
    m_state = ok ? State::Unlocked : State::Locked;
    if (ok)
        m_lockReason = LockReason::None;
    emit stateChanged();
    if (!ok)
        emit unlockRefused();
}

void ProfileSession::finishLocking(bool ok)
{
    m_waitingForLock = false;
    if (!ok) {
        emit lockProgressChanged();
        emit lockFailed();
        return;
    }
    m_state = State::Locked;
    emit stateChanged();
}

} // namespace wakaba
