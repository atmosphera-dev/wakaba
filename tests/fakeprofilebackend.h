// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "profilebackend.h"

#include <QDir>
#include <QList>
#include <QString>

#include <utility>

// A backend that waits until the test answers for it. It keeps passwords no longer
// than its real counterpart would, and only says whether they were right.
class FakeProfileBackend : public wakaba::ProfileBackend
{
public:
    enum class Kind { Create, Unlock, Lock, Remove, ChangePassword };

    struct Request
    {
        Kind kind;
        QString folder;
        Answer answer;
        bool hasRightPassword = false;
        PasswordAnswer passwordAnswer = {};
    };

    // With a letter that can be spelled in two ways.
    static QString rightPassword() { return QStringLiteral("correct hors\u00e9 battery"); }

    void create(const QString &folder, wakaba::Password password, Answer answer) override
    {
        requests.append({Kind::Create, folder, std::move(answer), isRight(password)});
    }

    void unlock(const QString &folder, wakaba::Password password, Answer answer) override
    {
        requests.append({Kind::Unlock, folder, std::move(answer), isRight(password)});
    }

    void lock(const QString &folder, Answer answer) override
    {
        requests.append({Kind::Lock, folder, std::move(answer)});
    }

    void lockGracefully(const QString &folder, Answer answer) override
    {
        ++gracefulLocks;
        lock(folder, std::move(answer));
    }

    bool canChangePassword() const override { return true; }

    void changePassword(const QString &folder, wakaba::Password current, wakaba::Password,
                        PasswordAnswer answer) override
    {
        requests.append({Kind::ChangePassword, folder, {}, isRight(current), std::move(answer)});
    }

    void remove(const QString &folder, Answer answer) override
    {
        requests.append({Kind::Remove, folder, std::move(answer)});
    }

    QList<Kind> kinds() const
    {
        QList<Kind> result;
        for (const Request &request : requests)
            result.append(request.kind);
        return result;
    }

    // Answers the oldest request that has no answer yet.
    void answer(bool ok)
    {
        const Request request = requests.at(m_answered++);
        if (request.kind == Kind::Create && ok && makesFolders)
            QDir().mkpath(request.folder);
        if (request.kind == Kind::Remove && ok)
            QDir(request.folder).removeRecursively();
        request.answer(ok);
    }

    // The same for a change of the password.
    void answer(wakaba::PasswordChange result)
    {
        const Request request = requests.at(m_answered++);
        request.passwordAnswer(result);
    }

    int waiting() const { return int(requests.size()) - m_answered; }

    // Everything that was asked, also after it was answered.
    QList<Request> requests;
    bool makesFolders = true;
    int gracefulLocks = 0;

private:
    static bool isRight(const wakaba::Password &password)
    {
        return password.text() == rightPassword();
    }

    int m_answered = 0;
};

// A new password, equal to the right one or not.
inline wakaba::Password passwordOf(const QString &text)
{
    // Not shared with text.
    QString copy(text.constData(), text.size());
    return wakaba::Password::take(copy);
}

// The right password as another keyboard types it.
inline wakaba::Password rightPasswordSpelledOtherwise()
{
    return passwordOf(QStringLiteral("correct horse\u0301 battery"));
}

inline wakaba::Password rightPassword()
{
    return passwordOf(FakeProfileBackend::rightPassword());
}
