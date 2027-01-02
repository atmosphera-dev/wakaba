// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profilepreferences.h"

#include <array>

namespace wakaba::profilepreferences {

namespace {

constexpr auto autoLockTime = "wakaba.auto_lock_time";
constexpr auto lockWithComputer = "wakaba.lock_with_computer";
constexpr auto popupNotice = "wakaba.popup_notice";
constexpr auto showSource = "wakaba.show_source";
constexpr auto homeDomains = "wakaba.home_domains";
constexpr auto connectorLines = "wakaba.connector_lines";
constexpr auto startPage = "wakaba.start_page";
constexpr auto siteLists = "wakaba.site_lists";

constexpr auto shown = "shown";
constexpr auto hidden = "hidden";
constexpr auto on = "on";
constexpr auto off = "off";

struct Preference
{
    const char *name;
    QString value;
};

// All of them are texts, so that a value written by a later Wakaba can be told apart
// from one that is missing.
std::array<Preference, 8> toPreferences(const ProfileSettings &settings)
{
    const auto toText = [](bool on) { return QString(QLatin1StringView(on ? shown : hidden)); };
    return {{
            {autoLockTime, autoLockTimeToText(settings.autoLock.time)},
            {lockWithComputer, withComputerToText(settings.autoLock.withComputer)},
            {popupNotice, toText(settings.popupNotice)},
            {showSource, toText(settings.showSource)},
            {homeDomains, QLatin1StringView(settings.homeDomains ? on : off)},
            {connectorLines, toText(settings.connectorLines)},
            {startPage, settings.startPage},
            {siteLists, siteListsToText(settings.sites)},
    }};
}

CefRefPtr<CefValue> toValue(const QString &text)
{
    CefRefPtr<CefValue> value = CefValue::Create();
    value->SetString(text.toStdString());
    return value;
}

std::optional<QString> textOf(CefRefPtr<CefPreferenceManager> preferences, const char *name)
{
    const CefRefPtr<CefValue> value = preferences->GetPreference(name);
    if (!value || value->GetType() != VTYPE_STRING)
        return std::nullopt;
    return QString::fromStdString(value->GetString().ToString());
}

} // namespace

void add(cef_preferences_type_t type, CefRawPtr<CefPreferenceRegistrar> registrar)
{
    if (type != CEF_PREFERENCES_TYPE_REQUEST_CONTEXT)
        return;
    for (const Preference &preference : toPreferences({}))
        registrar->AddPreference(preference.name, toValue(preference.value));
}

std::optional<ProfileSettings> read(CefRefPtr<CefPreferenceManager> preferences)
{
    const auto time = textOf(preferences, autoLockTime);
    const auto withComputer = textOf(preferences, lockWithComputer);
    const auto notice = textOf(preferences, popupNotice);
    const auto source = textOf(preferences, showSource);
    const auto home = textOf(preferences, homeDomains);
    const auto lines = textOf(preferences, connectorLines);
    const auto page = textOf(preferences, startPage);
    const auto sites = textOf(preferences, siteLists);
    if (!time || !withComputer || !notice || !source || !home || !lines || !page || !sites)
        return std::nullopt;

    ProfileSettings settings;
    settings.autoLock.time = autoLockTimeFromText(*time);
    settings.autoLock.withComputer = withComputerFromText(*withComputer);
    settings.popupNotice = *notice != QLatin1StringView(hidden);
    settings.showSource = *source != QLatin1StringView(hidden);
    settings.homeDomains = *home == QLatin1StringView(on);
    settings.connectorLines = *lines != QLatin1StringView(hidden);
    settings.startPage = *page;
    settings.sites = siteListsFromText(*sites);
    return settings;
}

bool write(CefRefPtr<CefPreferenceManager> preferences, const ProfileSettings &settings)
{
    const std::optional<ProfileSettings> before = read(preferences);
    if (!before)
        return false;
    const auto writeAll = [&](const ProfileSettings &all) {
        bool ok = true;
        for (const Preference &preference : toPreferences(all)) {
            CefString error;
            ok = preferences->SetPreference(preference.name, toValue(preference.value), error)
                    && ok;
        }
        return ok;
    };
    // CEF's true only validates the call. Alloy can fence the native journal
    // during retirement and leave the accepted values unchanged.
    if (writeAll(settings) && read(preferences) == settings)
        return true;
    writeAll(*before);
    return false;
}

} // namespace wakaba::profilepreferences
