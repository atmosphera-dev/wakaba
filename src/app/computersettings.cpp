// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "computersettings.h"

#include "profileicons.h"

#include <QDir>

#include <utility>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

const QString noProfileKey = u"noProfileIcon"_s;
const QString guestKey = u"guestIcon"_s;
const QString noProfileColorKey = u"noProfileColor"_s;
const QString guestColorKey = u"guestColor"_s;
const QString sourceKey = u"showSource"_s;

QList<SettingDeclaration> declarations()
{
    return {{noProfileKey, u"no-profile"_s},
            {guestKey, u"guest"_s},
            {noProfileColorKey, QString()},
            {guestColorKey, QString()},
            {sourceKey, true}};
}

} // namespace

ComputerSettings::ComputerSettings(const QString &path, IsIcon isIcon, QObject *parent)
    : QObject(parent), m_settings(declarations(), path, m_parent), m_isIcon(std::move(isIcon))
{
}

ComputerSettings::ComputerSettings(const QString &folder, QObject *parent)
    : ComputerSettings(
              QDir(folder).filePath(u"settings.json"_s),
              [](const QString &id) { return !ProfileIcons().picture(id, 64).isEmpty(); }, parent)
{
}

QString ComputerSettings::icon(const QString &key) const
{
    const QString stored = std::get<QString>(*m_settings.value(key));
    return m_isIcon(stored) ? stored : std::get<QString>(*m_settings.defaultValue(key));
}

QString ComputerSettings::noProfileIcon() const
{
    return icon(noProfileKey);
}

QString ComputerSettings::guestIcon() const
{
    return icon(guestKey);
}

QString ComputerSettings::noProfileColor() const
{
    return std::get<QString>(*m_settings.value(noProfileColorKey));
}

QString ComputerSettings::guestColor() const
{
    return std::get<QString>(*m_settings.value(guestColorKey));
}

bool ComputerSettings::showSource() const
{
    return std::get<bool>(*m_settings.value(sourceKey));
}

void ComputerSettings::pickNoProfileIcon(const QString &id)
{
    pickIcon(noProfileKey, id);
}

void ComputerSettings::pickGuestIcon(const QString &id)
{
    pickIcon(guestKey, id);
}

void ComputerSettings::pickIcon(const QString &key, const QString &id)
{
    // No icon has an empty name, so the usual one counts again, in an earlier version as well.
    if (!id.isEmpty() && !m_isIcon(id))
        return;
    m_iconProblem = store(key, id);
    emit changed();
}

void ComputerSettings::pickNoProfileColor(const QString &id)
{
    pickColor(noProfileColorKey, id);
}

void ComputerSettings::pickGuestColor(const QString &id)
{
    pickColor(guestColorKey, id);
}

void ComputerSettings::pickColor(const QString &key, const QString &id)
{
    m_colorProblem = store(key, id);
    emit changed();
}

void ComputerSettings::setShowSource(bool show)
{
    m_sourceProblem = store(sourceKey, show);
    emit changed();
}

QString ComputerSettings::store(const QString &key, const SettingValue &value)
{
    auto result = m_settings.setValue(key, value);
    // Nothing in a damaged file is worth keeping. One that only can't be read is left alone.
    if (result == SetSettingResult::FileNotUsable
        && m_settings.fileStatus() == JsonFileStatus::Invalid && m_settings.reset())
        result = m_settings.setValue(key, value);
    return result == SetSettingResult::Stored ? QString()
                                              : tr("This setting could not be saved. Try again.");
}

} // namespace wakaba
