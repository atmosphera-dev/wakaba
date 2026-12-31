// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "addressattempts.h"

#include <QString>
#include <QStringList>

namespace wakaba {

// What was given to the program to show.
struct StartAddress
{
    AddressAttempts address = {};
    // Instead of an address: a text that is none, like the path of a file.
    QString notAnAddress = {};
    // When it was given; see platform::startMoment(). Tabs are in this order.
    qint64 started = 0;

    bool isEmpty() const { return address.first.isEmpty() && notAnAddress.isEmpty(); }
    bool operator==(const StartAddress &) const = default;
};

// From the arguments of the program without its name. Empty when there are none.
StartAddress startAddress(const QStringList &arguments);

} // namespace wakaba
