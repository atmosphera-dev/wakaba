// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>

#include <functional>

class QQuickWindow;

namespace wakaba {

// Runs GUI-thread work after newly published state has been synchronized and
// its frame submitted. An older frame that is already rendering does not count.
// Destroying the window cancels the work and releases its captures.
class FrameAction final : public QObject
{
public:
    FrameAction(QQuickWindow *window, std::function<void()> work);

private:
    void synchronized();
    void frameEnded();

    std::function<void()> m_work;
    bool m_synchronized = false;
};

} // namespace wakaba
