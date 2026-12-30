// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profilesettingseditor.h"

namespace wakaba {

ProfileSettingsEditor::ProfileSettingsEditor(ProfileSettingsStore &store, const QUuid &profile,
                                             QObject *parent)
    : QObject(parent), m_store(store), m_profile(profile)
{
    reload();
}

QList<int> ProfileSettingsEditor::lockChoices() const
{
    QList<int> choices;
    for (const AutoLockTime time : autoLockTimes())
        choices.append(toMinutes(time));
    return choices;
}

void ProfileSettingsEditor::reload()
{
    if (m_retired)
        return;
    const auto stored = m_store.settings(m_profile);
    m_available = stored.has_value();
    m_settings = stored.value_or(ProfileSettings());
    emit changed();
}

bool ProfileSettingsEditor::save(const ProfileSettings &settings)
{
    if (m_retired || !m_available)
        return false;
    const bool ok = m_store.setSettings(m_profile, settings);
    reload();
    return ok;
}

void ProfileSettingsEditor::setLockMinutes(int minutes)
{
    const auto time = autoLockTimeFromMinutes(minutes);
    if (!time || m_retired)
        return;
    ProfileSettings next = m_settings;
    next.autoLock.time = *time;
    m_lockProblem = save(next) ? QString() : tr("This setting could not be saved. Try again.");
    emit changed();
}

void ProfileSettingsEditor::setLockWithComputer(bool on)
{
    if (m_retired)
        return;
    ProfileSettings next = m_settings;
    next.autoLock.withComputer = on;
    m_lockProblem = save(next) ? QString() : tr("This setting could not be saved. Try again.");
    emit changed();
}

void ProfileSettingsEditor::setPopupNotice(bool on)
{
    if (m_retired)
        return;
    ProfileSettings next = m_settings;
    next.popupNotice = on;
    m_popupProblem = save(next) ? QString() : tr("This setting could not be saved. Try again.");
    emit changed();
}

void ProfileSettingsEditor::setShowSource(bool show)
{
    if (m_retired)
        return;
    ProfileSettings next = m_settings;
    next.showSource = show;
    m_sourceProblem = save(next) ? QString() : tr("This setting could not be saved. Try again.");
    emit changed();
}

void ProfileSettingsEditor::retire()
{
    m_retired = true;
    m_available = false;
    m_settings = {};
    m_lockProblem.clear();
    m_popupProblem.clear();
    m_sourceProblem.clear();
    emit changed();
}

} // namespace wakaba
