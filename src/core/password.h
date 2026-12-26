// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>
#include <QStringView>

#include <memory>

QT_BEGIN_NAMESPACE
class QDebug;
QT_END_NAMESPACE

namespace wakaba {

// A password on its way to the one who checks it. There is only ever one of it: it
// can be moved but not copied, and it is overwritten in memory when it goes away.
class Password
{
public:
    Password() = default;
    // Takes the text out of the string, which is empty afterwards. The memory of the
    // string is overwritten too, unless another string shares it.
    static Password take(QString &text);

    Password(Password &&other) noexcept;
    Password &operator=(Password &&other) noexcept;
    ~Password() { wipe(); }

    bool isEmpty() const { return m_size == 0; }
    // Valid until the password is moved or wiped. Copies of it are not wiped.
    QStringView text() const { return {m_text.get(), m_size}; }

    void wipe();

private:
    std::unique_ptr<QChar[]> m_text;
    qsizetype m_size = 0;
};

// The password with one spelling for letters that Unicode can write in two ways (form
// NFC). Keyboards differ in this, and the same password has to be the same key.
Password inOneSpelling(Password password);

// Passwords must not get into logs.
QDebug operator<<(QDebug, const Password &) = delete;

} // namespace wakaba
