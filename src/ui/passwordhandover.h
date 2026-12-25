// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "secrettext.h"

#include <QObject>
#include <QString>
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
    ~PasswordHandover() override { withdraw(); }

    // Gives the password away; there is nothing left to take afterwards. No other
    // string shares its memory, so whoever takes it can overwrite it.
    QString take() { return std::exchange(m_password, {}); }

private:
    friend class PasswordInput;

    void offer(QString &&password)
    {
        withdraw();
        m_password = std::move(password);
    }
    void withdraw() { overwrite(m_password); }

    QString m_password;
};

} // namespace wakaba
