// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profilepreferences.h"
#include "include/cef_api_hash.h"

#include <QHash>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

class Preferences : public CefPreferenceManager
{
public:
    Preferences()
    {
        const ProfileSettings defaults;
        values = {{u"wakaba.auto_lock_time"_s, autoLockTimeToText(defaults.autoLock.time)},
                  {u"wakaba.lock_with_computer"_s, withComputerToText(true)},
                  {u"wakaba.popup_notice"_s, u"shown"_s},
                  {u"wakaba.show_source"_s, u"shown"_s},
                  {u"wakaba.home_domains"_s, u"off"_s},
                  {u"wakaba.connector_lines"_s, u"shown"_s},
                  {u"wakaba.start_page"_s, u""_s},
                  {u"wakaba.site_lists"_s, siteListsToText({})}};
    }

    bool HasPreference(const CefString &name) override
    {
        return values.contains(QString::fromStdString(name.ToString()));
    }
    CefRefPtr<CefValue> GetPreference(const CefString &name) override
    {
        const auto found = values.constFind(QString::fromStdString(name.ToString()));
        if (found == values.cend())
            return nullptr;
        auto value = CefValue::Create();
        value->SetString(found->toStdString());
        return value;
    }
    CefRefPtr<CefDictionaryValue> GetAllPreferences(bool) override { return nullptr; }
    bool CanSetPreference(const CefString &) override { return true; }
    bool SetPreference(const CefString &name, CefRefPtr<CefValue> value, CefString &) override
    {
        ++writes;
        if (writes == refuseWrite)
            return false;
        if (!ignore)
            values[QString::fromStdString(name.ToString())] =
                    QString::fromStdString(value->GetString().ToString());
        return true;
    }
    CefRefPtr<CefRegistration> AddPreferenceObserver(const CefString &,
                                                     CefRefPtr<CefPreferenceObserver>) override
    {
        return nullptr;
    }

    QHash<QString, QString> values;
    bool ignore = false;
    int writes = 0;
    int refuseWrite = -1;

private:
    IMPLEMENT_REFCOUNTING(Preferences);
};

ProfileSettings changed()
{
    ProfileSettings settings;
    settings.autoLock.time = *autoLockTimeFromMinutes(30);
    settings.autoLock.withComputer = false;
    settings.popupNotice = false;
    settings.showSource = false;
    settings.homeDomains = true;
    settings.connectorLines = false;
    settings.startPage = u"<h1>B\u00fccher & \U0001f30b</h1>\n"_s;
    settings.sites.block(u"youtube.com"_s);
    settings.sites.allow(u"classroom.google.com"_s);
    return settings;
}

} // namespace

class TestProfilePreferences : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        // Select the ABI before making CEF values, as Engine does at startup.
        const char *hash = cef_api_hash(CEF_API_VERSION, 0);
        QVERIFY(hash);
        QCOMPARE(QByteArray(hash), QByteArray(CEF_API_HASH_PLATFORM));
    }

    void successfulWrite()
    {
        CefRefPtr<Preferences> preferences = new Preferences;
        QCOMPARE(profilepreferences::read(preferences), std::optional(ProfileSettings()));
        QVERIFY(profilepreferences::write(preferences, changed()));
        QCOMPARE(profilepreferences::read(preferences), std::optional(changed()));
    }

    // Each of them has a value of its own.
    void sourceAndNoticeAreApart()
    {
        CefRefPtr<Preferences> preferences = new Preferences;
        ProfileSettings settings;
        settings.showSource = false;
        QVERIFY(profilepreferences::write(preferences, settings));
        QCOMPARE(preferences->values.value(u"wakaba.show_source"_s), u"hidden"_s);
        QCOMPARE(preferences->values.value(u"wakaba.popup_notice"_s), u"shown"_s);
        QCOMPARE(profilepreferences::read(preferences), std::optional(settings));
        preferences->values[u"wakaba.show_source"_s] = u"from a later version"_s;
        QCOMPARE(profilepreferences::read(preferences), std::optional(ProfileSettings()));
    }

    // The profile then opens nothing. Another setting can still be changed, and doesn't make
    // empty lists of it.
    void unknownListsOfSitesStay()
    {
        CefRefPtr<Preferences> preferences = new Preferences;
        const QString later = uR"({"allowed":[],"blocked":[],"times":["8:00"]})"_s;
        preferences->values[u"wakaba.site_lists"_s] = later;
        auto settings = profilepreferences::read(preferences);
        QVERIFY(settings);
        QVERIFY(!settings->sites.areReadable());
        settings->popupNotice = false;
        QVERIFY(profilepreferences::write(preferences, *settings));
        QCOMPARE(preferences->values.value(u"wakaba.site_lists"_s), later);
        QCOMPARE(preferences->values.value(u"wakaba.popup_notice"_s), u"hidden"_s);
    }

    void listsOfSitesThatAreGone()
    {
        CefRefPtr<Preferences> preferences = new Preferences;
        preferences->values.remove(u"wakaba.site_lists"_s);
        QCOMPARE(profilepreferences::read(preferences), std::nullopt);
    }

    void unknownHomeDomainsAreOff()
    {
        CefRefPtr<Preferences> preferences = new Preferences;
        preferences->values[u"wakaba.home_domains"_s] = u"from a later version"_s;
        QCOMPARE(profilepreferences::read(preferences), std::optional(ProfileSettings()));
    }

    void unknownConnectorLinesAreShown()
    {
        CefRefPtr<Preferences> preferences = new Preferences;
        preferences->values[u"wakaba.connector_lines"_s] = u"from a later version"_s;
        QCOMPARE(profilepreferences::read(preferences), std::optional(ProfileSettings()));
    }

    void unknownComputerLockUsesTheDefault()
    {
        CefRefPtr<Preferences> preferences = new Preferences;
        preferences->values[u"wakaba.lock_with_computer"_s] = u"from a later version"_s;
        QCOMPARE(profilepreferences::read(preferences), std::optional(ProfileSettings()));
    }

    void acceptedButIgnoredIsNotSaved()
    {
        CefRefPtr<Preferences> preferences = new Preferences;
        preferences->ignore = true;
        QVERIFY(!profilepreferences::write(preferences, changed()));
        QCOMPARE(profilepreferences::read(preferences), std::optional(ProfileSettings()));
    }

    void partialRefusalRestoresTheOriginal()
    {
        CefRefPtr<Preferences> preferences = new Preferences;
        preferences->refuseWrite = 2;
        QVERIFY(!profilepreferences::write(preferences, changed()));
        QCOMPARE(profilepreferences::read(preferences), std::optional(ProfileSettings()));
    }

    void missingSettingsAreNotReplacedWithDefaults()
    {
        CefRefPtr<Preferences> preferences = new Preferences;
        preferences->values.remove(u"wakaba.popup_notice"_s);
        QVERIFY(!profilepreferences::read(preferences));
        QVERIFY(!profilepreferences::write(preferences, changed()));
        QCOMPARE(preferences->writes, 0);
    }
};

QTEST_GUILESS_MAIN(TestProfilePreferences)
#include "tst_profilepreferences.moc"
