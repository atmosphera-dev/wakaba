// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "downloadlist.h"

#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

// Makes the list known to QML, which its library does without.
struct DownloadListType
{
    Q_GADGET
    QML_FOREIGN(wakaba::DownloadList)
    QML_NAMED_ELEMENT(DownloadList)
};

} // namespace wakaba
