// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "problemwindow.h"

#include <QQmlComponent>

namespace wakaba {

using namespace Qt::StringLiterals;

ProblemWindow::ProblemWindow(Problem problem, QObject *parent) : QObject(parent)
{
    QQmlComponent component(&m_qml, "Wakaba", "ProblemWindow");
    QObject *object = component.createWithInitialProperties(
            {{u"waiting"_s, problem == Problem::NoAnswer}});
    m_window.reset(qobject_cast<QQuickWindow *>(object));
    if (!m_window) {
        qWarning("%s", qPrintable(component.errorString()));
        delete object;
        return;
    }
    connect(m_window.get(), SIGNAL(dismissed()), this, SIGNAL(dismissed()));
}

ProblemWindow::~ProblemWindow()
{
    if (m_window)
        m_window->disconnect(this);
}

} // namespace wakaba
