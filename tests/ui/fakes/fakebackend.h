// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "passwordhandover.h"

#include <QObject>
#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

// Takes passwords like the real backend does, but gives them to the tests.
class FakeBackend : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    using QObject::QObject;

    Q_INVOKABLE QString take(wakaba::PasswordHandover *password) const
    {
        return password ? password->take().text().toString() : QString();
    }
};

} // namespace wakaba
