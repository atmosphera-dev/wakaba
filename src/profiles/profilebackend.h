// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "password.h"

#include <QString>

#include <functional>
#include <utility>

namespace wakaba {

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

    // Lets go of a locked profile and deletes its folder. True means that nothing is there any
    // more, also if there was nothing before. Otherwise it can be asked again.
    virtual void remove(const QString &folder, Answer answer) = 0;
};

} // namespace wakaba
