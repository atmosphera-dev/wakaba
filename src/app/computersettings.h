// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "globalsettings.h"

#include <QObject>
#include <QtQmlIntegration/qqmlintegration.h>

#include <functional>

namespace wakaba {

// The settings of No profile and Guest, for everyone on this computer. Those two remember
// nothing themselves. Only what somebody picks here is stored, and never because of browsing:
// until then there is not even a file.
class ComputerSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("The program has one.")
    // Names from the picture book, or the two pictures that only these have until one is picked.
    Q_PROPERTY(QString noProfileIcon READ noProfileIcon NOTIFY changed)
    Q_PROPERTY(QString guestIcon READ guestIcon NOTIFY changed)
    // Names of colors for the window around the page. Empty for the one that goes with the
    // picture, and so is one that this version doesn't know.
    Q_PROPERTY(QString noProfileColor READ noProfileColor NOTIFY changed)
    Q_PROPERTY(QString guestColor READ guestColor NOTIFY changed)
    // Whether the source is beside the page at first. The menu changes that for a window, and
    // not here.
    Q_PROPERTY(bool showSource READ showSource NOTIFY changed)
    // Why the last choice was not stored. Empty after one that was.
    Q_PROPERTY(QString iconProblem READ iconProblem NOTIFY changed)
    Q_PROPERTY(QString colorProblem READ colorProblem NOTIFY changed)
    Q_PROPERTY(QString sourceProblem READ sourceProblem NOTIFY changed)

public:
    // Whether there is an icon with this name. One that is stored but unknown, perhaps from a
    // later Wakaba, stays in the file, and the usual one is shown.
    using IsIcon = std::function<bool(const QString &id)>;

    ComputerSettings(const QString &path, IsIcon isIcon, QObject *parent = nullptr);
    // Those beside the list of profiles in this folder, with the icons of the picture book.
    explicit ComputerSettings(const QString &folder, QObject *parent = nullptr);

    QString noProfileIcon() const;
    QString guestIcon() const;
    QString noProfileColor() const;
    QString guestColor() const;
    bool showSource() const;
    QString iconProblem() const { return m_iconProblem; }
    QString colorProblem() const { return m_colorProblem; }
    QString sourceProblem() const { return m_sourceProblem; }

    // An empty one is as if nothing had been picked.
    Q_INVOKABLE void pickNoProfileIcon(const QString &id);
    Q_INVOKABLE void pickGuestIcon(const QString &id);
    Q_INVOKABLE void pickNoProfileColor(const QString &id);
    Q_INVOKABLE void pickGuestColor(const QString &id);
    Q_INVOKABLE void setShowSource(bool show);

signals:
    void changed();

private:
    QString icon(const QString &key) const;
    void pickIcon(const QString &key, const QString &id);
    void pickColor(const QString &key, const QString &id);
    QString store(const QString &key, const SettingValue &value);

    const NoParentSettings m_parent;
    GlobalSettings m_settings;
    const IsIcon m_isIcon;
    QString m_iconProblem;
    QString m_colorProblem;
    QString m_sourceProblem;
};

} // namespace wakaba
