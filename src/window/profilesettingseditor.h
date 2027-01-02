// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "profilesettings.h"

#include <QObject>
#include <QStringList>
#include <QVariantMap>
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
    Q_PROPERTY(bool homeDomains READ homeDomains NOTIFY changed)
    Q_PROPERTY(bool connectorLines READ connectorLines NOTIFY changed)
    Q_PROPERTY(QString lockProblem READ lockProblem NOTIFY changed)
    Q_PROPERTY(QString popupProblem READ popupProblem NOTIFY changed)
    Q_PROPERTY(QString sourceProblem READ sourceProblem NOTIFY changed)
    Q_PROPERTY(QString homeDomainsProblem READ homeDomainsProblem NOTIFY changed)
    Q_PROPERTY(bool available READ available NOTIFY changed)
    // The lists of sites, the way people read them.
    Q_PROPERTY(QStringList allowedSites READ allowedSites NOTIFY changed)
    Q_PROPERTY(QStringList blockedSites READ blockedSites NOTIFY changed)
    // Why they could not be read or changed.
    Q_PROPERTY(QString sitesProblem READ sitesProblem NOTIFY changed)
    // What was removed last and can be put back, and from which list.
    Q_PROPERTY(QString removedSite READ removedSite NOTIFY changed)
    Q_PROPERTY(bool removedFromAllowed READ removedFromAllowed NOTIFY changed)

public:
    ProfileSettingsEditor(ProfileSettingsStore &store, const QUuid &profile,
                          QObject *parent = nullptr);
    QList<int> lockChoices() const;
    int lockMinutes() const { return toMinutes(m_settings.autoLock.time); }
    bool lockWithComputer() const { return m_settings.autoLock.withComputer; }
    bool popupNotice() const { return m_settings.popupNotice; }
    bool homeDomains() const { return m_settings.homeDomains; }
    bool showSource() const { return m_settings.showSource; }
    bool connectorLines() const { return m_settings.connectorLines; }
    QString lockProblem() const { return m_lockProblem; }
    QString popupProblem() const { return m_popupProblem; }
    QString sourceProblem() const { return m_sourceProblem; }
    QString homeDomainsProblem() const { return m_homeDomainsProblem; }
    bool available() const { return m_available; }
    QStringList allowedSites() const;
    QStringList blockedSites() const;
    QString sitesProblem() const;
    QString removedSite() const;
    bool removedFromAllowed() const { return m_removed.fromAllowed; }

    // What these lists mean, in a sentence about the profile with this handle.
    Q_INVOKABLE QString sitesSentence(const QString &handle, const QStringList &allowed,
                                      const QStringList &blocked) const;
    // What this text would add: "site" as it will count, or a "problem".
    Q_INVOKABLE QVariantMap previewSite(const QString &text, bool allowing) const;
    // Returns false when the lists are as they were.
    Q_INVOKABLE bool addSite(const QString &text, bool allowing);
    Q_INVOKABLE void removeSite(const QString &shownSite, bool allowing);
    Q_INVOKABLE void putBackSite();
    Q_INVOKABLE void setLockMinutes(int minutes);
    Q_INVOKABLE void setLockWithComputer(bool on);
    Q_INVOKABLE void setPopupNotice(bool on);
    Q_INVOKABLE void setShowSource(bool show);
    Q_INVOKABLE void setHomeDomains(bool on);
    Q_INVOKABLE void setConnectorLines(bool shown);
    Q_INVOKABLE void reload();
    Q_INVOKABLE void retire();

signals:
    void changed();

private:
    struct Removed
    {
        QString site;
        bool fromAllowed = false;
        // Where it was in its list.
        qsizetype place = 0;
    };

    bool save(const ProfileSettings &settings);
    bool saveSites(const SiteLists &sites);
    ProfileSettingsStore &m_store;
    const QUuid m_profile;
    ProfileSettings m_settings;
    QString m_lockProblem;
    QString m_popupProblem;
    QString m_sourceProblem;
    QString m_homeDomainsProblem;
    QString m_sitesProblem;
    Removed m_removed;
    bool m_available = false;
    bool m_retired = false;
};

} // namespace wakaba
