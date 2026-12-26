// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QUrl>
#include <QtQmlIntegration/qqmlintegration.h>

#include <optional>

namespace wakaba {

// The web page that a text typed by the user names, or nothing. Other schemes would reach
// the engine's internal pages and local files.
std::optional<QUrl> webAddress(const QString &text);

// The same for QML.
class AddressEntry : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;

    // Empty for nothing.
    Q_INVOKABLE QUrl read(const QString &text) const;
};

} // namespace wakaba
