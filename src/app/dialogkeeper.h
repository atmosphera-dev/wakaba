// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QWindow>
#include <QtQmlIntegration>

#include <optional>

namespace wakaba {

// Opens a dialog of QtQuick.Dialogs, and closes it so that nothing of it is left. Qt alone
// fails at that in two ways:
//
// Qt 6.12 lets its own dialog wait while the window below is not being drawn. It never stops
// listening for that window then, and opens the dialog again whenever the window is drawn,
// also long after it was closed. So this waits first, and Qt has no reason to.
//
// The dialog of the desktop's portal is a window of another program. Qt can't close it.
class DialogKeeper : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit DialogKeeper(QObject *parent = nullptr);
    ~DialogKeeper() override;

    Q_INVOKABLE void open(QObject *dialog, QWindow *window);
    Q_INVOKABLE void close();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void openWhenDrawn();
    void stopWaiting();

    QPointer<QObject> m_dialog;
    QPointer<QWindow> m_window;
    // The requests of the portal before it was opened, and its own, which are only known for
    // sure when another dialog follows.
    QStringList m_before;
    std::optional<QStringList> m_own;
};

} // namespace wakaba
