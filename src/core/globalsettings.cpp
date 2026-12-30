// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "globalsettings.h"

#include <QJsonValue>

namespace wakaba {

namespace {

bool sameType(const SettingValue &a, const SettingValue &b)
{
    return a.index() == b.index();
}

QJsonValue toJson(const SettingValue &value)
{
    return std::visit([](const auto &v) { return QJsonValue(v); }, value);
}

std::optional<SettingValue> fromJson(const QJsonValue &json)
{
    if (json.isBool())
        return json.toBool();
    if (json.isString())
        return json.toString();
    // toInteger() returns its argument for numbers that are not whole.
    if (json.isDouble() && json.toInteger(0) == json.toInteger(1))
        return json.toInteger();
    return std::nullopt;
}

} // namespace

std::optional<SettingValue> NoParentSettings::value(const QString &) const
{
    return std::nullopt;
}

GlobalSettings::GlobalSettings(const QList<SettingDeclaration> &declarations, const QString &path,
                               const ParentSettingsSource &parent)
    : m_file(path), m_parent(parent)
{
    for (const SettingDeclaration &declaration : declarations) {
        Q_ASSERT(!m_defaults.contains(declaration.key));
        m_defaults.insert(declaration.key, declaration.defaultValue);
    }
}

std::optional<SettingValue> GlobalSettings::value(const QString &key) const
{
    const std::optional<Effective> found = effective(key);
    return found ? std::optional(found->value) : std::nullopt;
}

std::optional<SettingSource> GlobalSettings::source(const QString &key) const
{
    const std::optional<Effective> found = effective(key);
    return found ? std::optional(found->source) : std::nullopt;
}

std::optional<SettingValue> GlobalSettings::defaultValue(const QString &key) const
{
    const auto declared = m_defaults.constFind(key);
    return declared == m_defaults.cend() ? std::nullopt : std::optional(*declared);
}

SetSettingResult GlobalSettings::setValue(const QString &key, const SettingValue &value)
{
    const auto declared = m_defaults.constFind(key);
    if (declared == m_defaults.cend())
        return SetSettingResult::UnknownKey;
    if (!sameType(*declared, value))
        return SetSettingResult::WrongType;
    if (m_parent.value(key))
        return SetSettingResult::SetByParent;

    switch (m_file.update([&](QJsonObject &content) { content.insert(key, toJson(value)); })) {
    case JsonWriteResult::Written:
        return SetSettingResult::Stored;
    case JsonWriteResult::Refused:
        return SetSettingResult::FileNotUsable;
    case JsonWriteResult::Failed:
        break;
    }
    return SetSettingResult::WriteFailed;
}

bool GlobalSettings::reset()
{
    return m_file.reset({}) == JsonWriteResult::Written;
}

std::optional<GlobalSettings::Effective> GlobalSettings::effective(const QString &key) const
{
    const auto declared = m_defaults.constFind(key);
    if (declared == m_defaults.cend())
        return std::nullopt;
    // A mistake in the parent's value must not unlock the setting.
    if (const std::optional<SettingValue> parent = m_parent.value(key))
        return Effective{sameType(*parent, *declared) ? *parent : *declared, SettingSource::Parent};
    if (const std::optional<SettingValue> stored = storedValue(key))
        return Effective{*stored, SettingSource::Stored};
    return Effective{*declared, SettingSource::Default};
}

// A stored value of the wrong type doesn't count.
std::optional<SettingValue> GlobalSettings::storedValue(const QString &key) const
{
    const std::optional<SettingValue> value = fromJson(m_file.content().value(key));
    return value && sameType(*value, m_defaults.value(key)) ? value : std::nullopt;
}

} // namespace wakaba
