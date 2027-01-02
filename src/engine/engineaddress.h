// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QUrl>

namespace wakaba {

// The address as the engine writes it when it tells about a page. What somebody typed, or a list
// names, can be written in another way: without the "/" of an empty path, with the usual port, or
// with letters that aren't ASCII. One that makes no sense to the engine stays as it is.
// For any thread.
QUrl engineAddress(const QUrl &address);

// Whether both lead to the same page, or to places in it, however they are written. An address
// of Wakaba's and one of the engine's are never compared in another way.
// The engine takes some names that Qt refuses, like "a!b.com", and then tells about them. Such a
// QUrl has no host: it is never the same as one of ours, and two of them differ only by what else
// is in them.
bool isSameDocument(const QUrl &a, const QUrl &b);

} // namespace wakaba
