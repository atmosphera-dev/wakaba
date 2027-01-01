// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

// Whether Alt or Super is held, which shows the other one of two places. It only looks: pages,
// menus and the desktop get these keys as always.
class OtherPlaceKey : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool held READ isHeld NOTIFY heldChanged)

public:
    explicit OtherPlaceKey(QObject *parent = nullptr);

    bool isHeld() const { return m_held; }

signals:
    void heldChanged();

private:
    void update();

    bool m_held = false;
};

} // namespace wakaba
