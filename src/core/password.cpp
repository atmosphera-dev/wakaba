// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "password.h"

#include <algorithm>
#include <atomic>
#include <utility>

namespace wakaba {

namespace {

// Compilers leave out ordinary writes to memory that nobody reads afterwards.
void overwrite(QChar *text, qsizetype size)
{
    volatile char16_t *units = reinterpret_cast<char16_t *>(text);
    for (qsizetype i = 0; i < size; ++i)
        units[i] = 0;
    std::atomic_signal_fence(std::memory_order_seq_cst);
}

} // namespace

Password Password::take(QString &text)
{
    Password password;
    password.m_text = std::make_unique<QChar[]>(size_t(text.size()));
    password.m_size = text.size();
    std::copy(text.cbegin(), text.cend(), password.m_text.get());

    // Writing to a shared string would only write to a new copy of it.
    if (text.isDetached())
        overwrite(text.data(), text.size());
    text.resize(0);
    return password;
}

Password::Password(Password &&other) noexcept
    : m_text(std::move(other.m_text)), m_size(std::exchange(other.m_size, 0))
{
}

Password &Password::operator=(Password &&other) noexcept
{
    if (this != &other) {
        wipe();
        m_text = std::move(other.m_text);
        m_size = std::exchange(other.m_size, 0);
    }
    return *this;
}

void Password::wipe()
{
    overwrite(m_text.get(), m_size);
    m_size = 0;
}

Password inOneSpelling(Password password)
{
    // Letters below this one have a single spelling, and nothing before them changes.
    constexpr QChar firstCombining(0x0300);
    const QStringView text = password.text();
    if (std::all_of(text.begin(), text.end(), [=](QChar unit) { return unit < firstCombining; }))
        return password;

    QString typed(text.data(), text.size());
    QString spelled = typed.normalized(QString::NormalizationForm_C);
    Password result = Password::take(spelled);
    // Overwrites the other string, which could have been the same one until now.
    Password::take(typed);
    return result;
}

} // namespace wakaba
