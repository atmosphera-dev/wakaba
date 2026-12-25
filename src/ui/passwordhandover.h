// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "password.h"

#include <QObject>
#include <QtQmlIntegration/qqmlintegration.h>

#include <utility>

namespace wakaba {

// A password on its way out of a PasswordInput. QML can pass it on but not read it,
// so no copy of it gets into the QML engine, which would never overwrite it.
//
// It has to be taken while the signal that brings it is being handled. What nobody
// took by then is overwritten.
class PasswordHandover : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("It comes from a PasswordInput.")

public:
    explicit PasswordHandover(QObject *parent = nullptr) : QObject(parent) { }

    // Gives the password away; there is nothing left to take afterwards.
    Password take() { return std::move(m_password); }

private:
    friend class PasswordInput;

    void offer(Password password) { m_password = std::move(password); }
    void withdraw() { m_password.wipe(); }

    Password m_password;
};

} // namespace wakaba
