// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pointingdevices.h"

#include <QInputDevice>

namespace wakaba {

PointingDevices PointingDevices::present()
{
    PointingDevices found;
    const auto devices = QInputDevice::devices();
    for (const QInputDevice *device : devices) {
        switch (device->type()) {
        case QInputDevice::DeviceType::Mouse:
        case QInputDevice::DeviceType::TouchPad:
        case QInputDevice::DeviceType::Stylus:
            found.mouse = true;
            break;
        case QInputDevice::DeviceType::TouchScreen:
            found.touch = true;
            break;
        default:
            break;
        }
    }
    if (!found.mouse && !found.touch)
        found.mouse = true;
    return found;
}

QByteArray engineSettingOf(const PointingDevices &devices)
{
    // Blink's PointerType and HoverType. The first two are for whatever is used most.
    constexpr int coarse = 2;
    constexpr int fine = 4;
    constexpr int noHover = 1;
    constexpr int hover = 2;
    const int pointers = (devices.mouse ? fine : 0) | (devices.touch ? coarse : 0);
    const int hovers = (devices.mouse ? hover : 0) | (devices.touch ? noHover : 0);
    return "primaryPointerType=" + QByteArray::number(devices.mouse ? fine : coarse)
            + ",primaryHoverType=" + QByteArray::number(devices.mouse ? hover : noHover)
            + ",availablePointerTypes=" + QByteArray::number(pointers)
            + ",availableHoverTypes=" + QByteArray::number(hovers);
}

} // namespace wakaba
