// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QQuickWindow>

#include <memory>

namespace wakaba {

// A small window that says why the program can't show what it should. It needs no engine.
class ProblemWindow : public QObject
{
    Q_OBJECT

public:
    // In the order of ProblemWindow.qml.
    enum class Problem {
        // The engine didn't start.
        CannotStart,
        // The Wakaba that runs already is silent.
        NoAnswer,
        // Something should open in a place that doesn't exist.
        UnknownPlace,
    };

    explicit ProblemWindow(Problem problem, QObject *parent = nullptr);
    ~ProblemWindow() override;

    // Null when it can't be made either.
    QQuickWindow *window() const { return m_window.get(); }

signals:
    // The kid has closed it.
    void dismissed();

private:
    QQmlEngine m_qml;
    std::unique_ptr<QQuickWindow> m_window;
};

} // namespace wakaba
