// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "password.h"

#include <QString>

#include <functional>
#include <utility>

namespace wakaba {

enum class PasswordChange {
    // Only the new password opens the profile now.
    Done,
    // The present password was another one. Nothing has changed.
    WrongPassword,
    // Only the old password opens the profile, as before.
    Failed,
    // It went wrong at the very end of writing. One of the two opens the profile, but nobody
    // knows which.
    Unknown,
};

// The one who encrypts profiles.
//
// Every request is answered once: later, never before the call returns, and in the
// thread it was made in. A refusal doesn't say why, because the engine doesn't: the
// password can be wrong, or the files damaged.
//
// The password belongs to the backend from the call on. It has to go away as soon
// as it was used.
class ProfileBackend
{
public:
    using Answer = std::function<void(bool ok)>;

    virtual ~ProfileBackend() = default;

    // Creates a profile in folder, which must not exist, and leaves it unlocked.
    virtual void create(const QString &folder, Password password, Answer answer) = 0;

    // Everything opened with an earlier unlock stays closed.
    virtual void unlock(const QString &folder, Password password, Answer answer) = 0;

    // Closes the pages of the profile and forgets its key. This can come while
    // create() or unlock() is still at work, which must then not leave the profile
    // unlocked. True means that the profile is locked, also if it was before; it is
    // never said earlier than that.
    virtual void lock(const QString &folder, Answer answer) = 0;

    // A kid-approved lock may finish accepted work and attempt a pre-flush.
    // Backends without such a stage still provide the same final lock answer.
    virtual void lockGracefully(const QString &folder, Answer answer)
    {
        lock(folder, std::move(answer));
    }

    // Whether changePassword() can do anything. It stays the same while the program runs.
    virtual bool canChangePassword() const = 0;

    // Changes the password of an unlocked profile, which stays unlocked, with its pages. When
    // it is locked meanwhile, the lock is only answered after this has ended, and the answer to
    // this one still says what counts. After Unknown, and when a failure has damaged more than
    // that, the profile has to be unlocked anew: it is locked before the answer.
    using PasswordAnswer = std::function<void(PasswordChange)>;
    virtual void changePassword(const QString &folder, Password current, Password next,
                                PasswordAnswer answer) = 0;

    // Lets go of a locked profile and deletes its folder. True means that nothing is there any
    // more, also if there was nothing before. Otherwise it can be asked again.
    virtual void remove(const QString &folder, Answer answer) = 0;
};

} // namespace wakaba
