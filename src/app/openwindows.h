// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QList>
#include <QObject>

class QWindow;

namespace wakaba {

// The windows of the program that are open. They belong to this list, and one that was
// closed is deleted.
class OpenWindows : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;
    ~OpenWindows() override;

    // A window that asks before it closes has the signals closingAsked(), when it shows a
    // question about that, and stayed(), when the user keeps it open after all.
    void add(QWindow *window);
    const QList<QWindow *> &windows() const { return m_windows; }

    bool isQuitting() const { return m_quitting; }

public slots:
    // Collects agreements one window at a time. Nothing closes before all agree.
    // Browser windows expose prepareClose(), finishClose(), resetClose(), closeReady().
    void quit();

signals:
    void allClosed();

private slots:
    void stay();
    void showAsking();
    void ready();
    void requestClose();

private:
    void closeNext();
    void remove(QWindow *window);

    QList<QWindow *> m_windows;
    bool m_quitting = false;
    // The one that was told to close, while quitting.
    QWindow *m_closing = nullptr;
    QList<QWindow *> m_prepared;
    QList<QWindow *> m_pending;
    bool m_committing = false;
};

// The window that should be closed first: the one that is used, or else the newest.
// Null when there is none.
QWindow *nextToClose(const QList<QWindow *> &windows, QWindow *used);

// Shows a window to the user wherever it is, also when it was minimized.
void bringForward(QWindow *window);

} // namespace wakaba
