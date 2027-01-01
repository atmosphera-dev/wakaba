// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "addressattempts.h"
#include "pageview.h"

#include <QObject>
#include <QUrl>
#include <QtQmlIntegration/qqmlintegration.h>

#include <optional>

namespace wakaba {

// Where to look for the web page that a text typed by the user names, or nothing. Other
// schemes would reach the engine's internal pages and local files.
std::optional<AddressAttempts> webAddress(const QString &text);

// The same for QML.
class AddressEntry : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;

    // Opens that page in the view. False when the text names none; then nothing happens.
    Q_INVOKABLE bool open(const QString &text, wakaba::PageView *view) const;
};

} // namespace wakaba
