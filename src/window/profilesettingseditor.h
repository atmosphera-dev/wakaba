// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "profilesettings.h"

#include <QObject>
#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

// Fixed to one unlock, never to the window's later selected profile.
class ProfileSettingsEditor : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Made for one unlocked profile")
    Q_PROPERTY(QList<int> lockChoices READ lockChoices CONSTANT)
    Q_PROPERTY(int lockMinutes READ lockMinutes NOTIFY changed)
    Q_PROPERTY(bool lockWithComputer READ lockWithComputer NOTIFY changed)
    Q_PROPERTY(bool popupNotice READ popupNotice NOTIFY changed)
    Q_PROPERTY(bool showSource READ showSource NOTIFY changed)
    Q_PROPERTY(QString lockProblem READ lockProblem NOTIFY changed)
    Q_PROPERTY(QString popupProblem READ popupProblem NOTIFY changed)
    Q_PROPERTY(QString sourceProblem READ sourceProblem NOTIFY changed)
    Q_PROPERTY(bool available READ available NOTIFY changed)

public:
    ProfileSettingsEditor(ProfileSettingsStore &store, const QUuid &profile,
                          QObject *parent = nullptr);
    QList<int> lockChoices() const;
    int lockMinutes() const { return toMinutes(m_settings.autoLock.time); }
    bool lockWithComputer() const { return m_settings.autoLock.withComputer; }
    bool popupNotice() const { return m_settings.popupNotice; }
    bool showSource() const { return m_settings.showSource; }
    QString lockProblem() const { return m_lockProblem; }
    QString popupProblem() const { return m_popupProblem; }
    QString sourceProblem() const { return m_sourceProblem; }
    bool available() const { return m_available; }
    Q_INVOKABLE void setLockMinutes(int minutes);
    Q_INVOKABLE void setLockWithComputer(bool on);
    Q_INVOKABLE void setPopupNotice(bool on);
    Q_INVOKABLE void setShowSource(bool show);
    Q_INVOKABLE void reload();
    Q_INVOKABLE void retire();

signals:
    void changed();

private:
    bool save(const ProfileSettings &settings);
    ProfileSettingsStore &m_store;
    const QUuid m_profile;
    ProfileSettings m_settings;
    QString m_lockProblem;
    QString m_popupProblem;
    QString m_sourceProblem;
    bool m_available = false;
    bool m_retired = false;
};

} // namespace wakaba
