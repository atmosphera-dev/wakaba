// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Stands in for InterActive.Foundation, which IAScrollBehavior asks for its settings. It has
// only what that needs, and goes away together with this folder.

#include <QObject>
#include <QString>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

namespace InterActive {

// How a touchpad coasts, the defaults of interactive. To be tuned by hand. The rest is in
// ScrollConstants in ScrollPhysics.h.
namespace scrolling {

// How fast coasting fades, per second: its speed is multiplied by exp(-this * seconds).
constexpr double coastDecay = 3;
// The same while fingers rest on the touchpad to stop it.
constexpr double holdDecay = 30;

} // namespace scrolling

class TokenGroup : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    double scrollCoastDecay() const { return scrolling::coastDecay; }
    double scrollHoldDecay() const { return scrolling::holdDecay; }

signals:
    void changed();
};

class Appearance : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(ScrollAppearance)

public:
    using QObject::QObject;

    const TokenGroup *motion() const { return &m_motion; }
    bool reducedMotion() const { return false; }

signals:
    void reducedMotionChanged();

private:
    TokenGroup m_motion;
};

class TokenSchema
{
public:
    // Accepts what the library accepts for the two values above.
    static bool validate(const QString &, const QString &name, const QVariant &value,
                         QVariant *normalized, QVariantList *diagnostics, const QString &path, bool)
    {
        const bool coast = name == QStringLiteral("scrollCoastDecay");
        bool isNumber = false;
        const double number = value.toDouble(&isNumber);
        if (isNumber && number >= (coast ? 0.5 : 15) && number <= (coast ? 15 : 150)) {
            *normalized = number;
            return true;
        }
        diagnostics->append(
                diagnostic(path, QStringLiteral("invalid-value"), QStringLiteral("Out of range")));
        return false;
    }
    static QVariantMap diagnostic(const QString &path, const QString &code, const QString &message)
    {
        return {{QStringLiteral("path"), path},
                {QStringLiteral("code"), code},
                {QStringLiteral("message"), message}};
    }
};

} // namespace InterActive
