// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profilesettingseditor.h"

#include <algorithm>
#include <optional>

using namespace Qt::StringLiterals;

namespace wakaba {

namespace {

QStringList toShow(const QStringList &sites)
{
    QStringList shown;
    for (const QString &site : sites)
        shown << siteToShow(site);
    return shown;
}

} // namespace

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

void ProfileSettingsEditor::setHomeDomains(bool on)
{
    if (m_retired)
        return;
    ProfileSettings next = m_settings;
    next.homeDomains = on;
    m_homeDomainsProblem =
            save(next) ? QString() : tr("This setting could not be saved. Try again.");
    emit changed();
}

void ProfileSettingsEditor::setConnectorLines(bool shown)
{
    if (m_retired)
        return;
    ProfileSettings next = m_settings;
    next.connectorLines = shown;
    save(next);
}

void ProfileSettingsEditor::retire()
{
    m_retired = true;
    m_available = false;
    m_settings = {};
    m_lockProblem.clear();
    m_popupProblem.clear();
    m_sourceProblem.clear();
    m_homeDomainsProblem.clear();
    m_sitesProblem.clear();
    m_removed = {};
    emit changed();
}

QStringList ProfileSettingsEditor::allowedSites() const
{
    return toShow(m_settings.sites.allowed);
}

QStringList ProfileSettingsEditor::blockedSites() const
{
    return toShow(m_settings.sites.blocked);
}

QString ProfileSettingsEditor::sitesProblem() const
{
    return m_settings.sites.areReadable()
            ? m_sitesProblem
            : tr("Wakaba can't read these lists. A newer Wakaba may have written them.");
}

QString ProfileSettingsEditor::removedSite() const
{
    return siteToShow(m_removed.site);
}

QString ProfileSettingsEditor::sitesSentence(const QString &handle, const QStringList &allowed,
                                             const QStringList &blocked) const
{
    // What is locked says nothing, and not that any site can open.
    if (!m_available)
        return {};
    if (!m_settings.sites.areReadable())
        return tr("No site opens in %1 until Wakaba can read its lists.").arg(handle);
    if (allowed.size() == 1)
        return tr("Only this site opens in %1. Everything else stays closed.").arg(handle);
    if (!allowed.isEmpty()) {
        const QStringList words{tr("two"), tr("three"), tr("four"),  tr("five"),
                                tr("six"), tr("seven"), tr("eight"), tr("nine")};
        const QString count = words.value(allowed.size() - 2, QString::number(allowed.size()));
        return tr("Only these %1 sites open in %2. Everything else stays closed.")
                .arg(count, handle);
    }
    return blocked.isEmpty() ? tr("Any site can open in %1.").arg(handle)
                             : tr("Any site can open in %1 except the blocked sites.").arg(handle);
}

QVariantMap ProfileSettingsEditor::previewSite(const QString &text, bool allowing) const
{
    if (!m_available)
        return {};
    const auto problem = [](const QString &words) { return QVariantMap{{u"problem"_s, words}}; };
    const std::optional<QString> site = siteFromText(text);
    if (!site)
        return problem(tr("That is not a site. Try classroom.google.com."));
    if (!isWholeSite(*site))
        return problem(tr("Type the whole address, like classroom.google.com."));
    const SiteLists &sites = m_settings.sites;
    if ((allowing ? sites.allowed : sites.blocked).contains(*site)) {
        return problem((allowing ? tr("%1 is on the list already.") : tr("%1 is blocked already."))
                               .arg(siteToShow(*site)));
    }
    return {{u"site"_s, siteToShow(*site)}};
}

bool ProfileSettingsEditor::addSite(const QString &text, bool allowing)
{
    const std::optional<QString> site = siteFromText(text);
    if (!site || !isWholeSite(*site))
        return false;
    SiteLists next = m_settings.sites;
    if (allowing)
        next.allow(*site);
    else
        next.block(*site);
    if (!saveSites(next))
        return false;
    // It is back, or on the other list.
    if (m_removed.site == *site) {
        m_removed = {};
        emit changed();
    }
    return true;
}

void ProfileSettingsEditor::removeSite(const QString &shownSite, bool allowing)
{
    const QStringList &list = allowing ? m_settings.sites.allowed : m_settings.sites.blocked;
    const qsizetype place = toShow(list).indexOf(shownSite);
    if (place < 0)
        return;
    const Removed removed{.site = list.at(place), .fromAllowed = allowing, .place = place};
    SiteLists next = m_settings.sites;
    next.remove(removed.site);
    if (!saveSites(next))
        return;
    m_removed = removed;
    emit changed();
}

void ProfileSettingsEditor::putBackSite()
{
    if (m_removed.site.isEmpty())
        return;
    SiteLists next = m_settings.sites;
    next.remove(m_removed.site);
    QStringList &list = m_removed.fromAllowed ? next.allowed : next.blocked;
    list.insert(std::min(m_removed.place, list.size()), m_removed.site);
    if (!saveSites(next))
        return;
    m_removed = {};
    emit changed();
}

bool ProfileSettingsEditor::saveSites(const SiteLists &sites)
{
    // Something that can't be read may be a rule, so it isn't written over.
    if (m_retired || !m_settings.sites.areReadable())
        return false;
    ProfileSettings next = m_settings;
    next.sites = sites;
    const bool ok = save(next);
    m_sitesProblem = ok ? QString() : tr("This list could not be saved. Try again.");
    emit changed();
    return ok;
}

} // namespace wakaba
