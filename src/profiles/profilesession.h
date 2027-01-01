// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "profilebackend.h"

#include <QObject>
#include <QString>

#include <functional>

namespace wakaba {

// Whether one profile is locked, and the way from one to the other. It starts
// locked. It must be locked again before it is destroyed.
class ProfileSession : public QObject
{
    Q_OBJECT
    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(LockReason lockReason READ lockReason NOTIFY stateChanged)

public:
    enum class State {
        Locked,
        Unlocking,
        Unlocked,
        // Also after the backend failed to lock: until it says otherwise, the
        // profile may still be open, and nobody is told that it is locked.
        Locking,
    };
    Q_ENUM(State)

    enum class LockReason {
        // Not locked since Wakaba started.
        None,
        Kid,
        Idle,
        Sleep,
        ScreenLock,
        UserSwitch,
        Closing,
        // The engine could not read or write the profile any more.
        Trouble,
    };
    Q_ENUM(LockReason)

    // How locking goes.
    enum class LockProgress {
        // It is locked, or nobody asked for it.
        Done,
        Working,
        // The backend could not do it. It can be tried again.
        Failed,
    };
    Q_ENUM(LockProgress)

    // The backend must outlive this object.
    ProfileSession(QString folder, ProfileBackend &backend, QObject *parent = nullptr);

    State state() const { return m_state; }
    // Why it was locked the last time; kept until it is unlocked again.
    LockReason lockReason() const { return m_lockReason; }

    LockProgress lockProgress() const;

    // These need a locked profile and a password that is not empty, and return
    // false otherwise. The password is gone in any case.
    //
    // created is told whether there is a new profile, even if it was locked before
    // it was finished.
    bool create(Password password, std::function<void(bool ok)> created = {});
    bool unlock(Password password);

    // Needs an unlocked profile and two passwords that are not empty, and returns false
    // otherwise, or while another change is under way. Both passwords are gone in any case.
    // changed is told how it went, also if the profile was locked meanwhile.
    bool changePassword(Password current, Password next,
                        std::function<void(PasswordChange)> changed);
    bool isChangingPassword() const { return m_changingPassword; }

    // Locks the profile, or stops unlocking it. Returns false when there is nothing
    // to do. After a failure it can be called again; the first reason stays,
    // except that a safety lock supersedes a graceful lock. For a profile the
    // backend locked by itself, this has to be called as well.
    bool lock(LockReason reason);

signals:
    void stateChanged();
    // The profile stayed locked.
    void unlockRefused();
    void lockFailed();
    void lockFinished(bool locked);
    // Locking failed, or is tried again. Everything else comes with stateChanged().
    void lockProgressChanged();
    void changingPasswordChanged();

private:
    // The only way for a password to the backend, for creating and for unlocking.
    using Open = void (ProfileBackend::*)(const QString &folder, Password password,
                                          ProfileBackend::Answer answer);
    // opened is told how it went, even if the profile was locked meanwhile.
    bool open(Open request, Password password, ProfileBackend::Answer opened);
    // The answer to the request made now. Answers to earlier requests, and second
    // answers, do nothing.
    ProfileBackend::Answer expectAnswer(void (ProfileSession::*handle)(bool ok));
    void finishOpening(bool ok);
    void finishLocking(bool ok);

    const QString m_folder;
    ProfileBackend &m_backend;
    State m_state = State::Locked;
    LockReason m_lockReason = LockReason::None;
    // Goes up with every request and with every answer that counts.
    quint64 m_request = 0;
    bool m_waitingForLock = false;
    bool m_waitingGracefully = false;
    bool m_changingPassword = false;
};

} // namespace wakaba
