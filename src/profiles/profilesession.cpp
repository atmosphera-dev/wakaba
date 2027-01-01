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

bool ProfileSession::changePassword(Password current, Password next,
                                    std::function<void(PasswordChange)> changed)
{
    if (m_state != State::Unlocked || m_changingPassword || current.isEmpty() || next.isEmpty())
        return false;
    m_changingPassword = true;
    m_backend.changePassword(
            m_folder, inOneSpelling(std::move(current)), inOneSpelling(std::move(next)),
            [self = QPointer(this), changed = std::move(changed)](PasswordChange result) {
                if (self)
                    self->m_changingPassword = false;
                if (changed)
                    changed(result);
                if (self)
                    emit self->changingPasswordChanged();
            });
    emit changingPasswordChanged();
    return true;
}

bool ProfileSession::lock(LockReason reason)
{
    const bool graceful = reason == LockReason::Kid || reason == LockReason::Closing;
    const bool safety = reason == LockReason::Idle || reason == LockReason::Sleep
            || reason == LockReason::ScreenLock || reason == LockReason::UserSwitch
            || reason == LockReason::Trouble;
    const bool replacesGraceful = safety
            && (m_waitingGracefully || m_lockReason == LockReason::Kid
                || m_lockReason == LockReason::Closing);
    if (m_state == State::Locked
        || (m_waitingForLock && !(replacesGraceful && m_waitingGracefully)))
        return false;
    const bool isRetry = m_state == State::Locking;
    m_waitingForLock = true;
    m_waitingGracefully = graceful;
    m_state = State::Locking;
    if (!isRetry || replacesGraceful)
        m_lockReason = reason;
    const auto answer = expectAnswer(&ProfileSession::finishLocking);
    const auto request = m_request;
    const QPointer self(this);
    // Visible state retires before the backend can ask native LockAsync.
    if (isRetry && !replacesGraceful)
        emit lockProgressChanged();
    else
        emit stateChanged();
    if (!self || m_request != request)
        return true;
    if (graceful)
        m_backend.lockGracefully(m_folder, answer);
    else
        m_backend.lock(m_folder, answer);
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
    m_waitingGracefully = false;
    const QPointer self(this);
    if (!ok) {
        emit lockProgressChanged();
        if (self)
            emit lockFailed();
        if (self)
            emit lockFinished(false);
        return;
    }
    m_state = State::Locked;
    emit stateChanged();
    if (self)
        emit lockFinished(true);
}

} // namespace wakaba
