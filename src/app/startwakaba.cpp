// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "startwakaba.h"

#include "platform.h"
#include "startaddress.h"

#include <QCoreApplication>
#include <QProcess>

namespace wakaba {

using namespace Qt::StringLiterals;

bool startWakaba(const StartRequest &request, QProcessEnvironment environment)
{
    // It would start and end without a window, and whoever asked would think that all is well.
    if (!platform::namesScreen(environment))
        return false;
    if (request.activation.isEmpty())
        environment.remove(u"XDG_ACTIVATION_TOKEN"_s);
    else
        environment.insert(u"XDG_ACTIVATION_TOKEN"_s, QString::fromUtf8(request.activation));
    QProcess wakaba;
    wakaba.setProgram(QCoreApplication::applicationFilePath());
    wakaba.setArguments(argumentsFor(request));
    wakaba.setProcessEnvironment(environment);
    wakaba.setStandardInputFile(QProcess::nullDevice());
    wakaba.setStandardOutputFile(QProcess::nullDevice());
    wakaba.setStandardErrorFile(QProcess::nullDevice());
    return wakaba.startDetached();
}

} // namespace wakaba
