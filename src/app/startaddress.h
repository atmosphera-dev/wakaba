// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "addressattempts.h"
#include "onlyprogram.h"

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
    // See StartRequest.
    QString place = {};
    bool newWindow = false;

    // Whether there is nothing to show.
    bool isEmpty() const { return address.first.isEmpty() && notAnAddress.isEmpty(); }
    bool operator==(const StartAddress &) const = default;
};

// What the arguments of the program, without its name, ask for, as it can be handed to the
// program that runs already. These can come before the address:
//
//   --place ID      where to open it; see Place
//   --new-window    in a window of its own
//
// Without an address the place itself is shown.
StartRequest startRequest(const QStringList &arguments);
// The other way round, for starting a program with it. The activation isn't among them.
QStringList argumentsFor(const StartRequest &request);
// For a text alone, whatever it is.
StartRequest requestFor(const QString &text);
// What to show for that. Nothing in a request is trusted: it can come from another process.
StartAddress startAddressOf(const StartRequest &request);
// Both in one. Empty when there are no arguments.
StartAddress startAddress(const QStringList &arguments);

} // namespace wakaba
