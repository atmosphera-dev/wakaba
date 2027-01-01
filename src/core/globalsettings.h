// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "jsonfile.h"

#include <QHash>
#include <QList>
#include <QString>

#include <optional>
#include <variant>

namespace wakaba {

// The alternative in use is the type of the setting.
using SettingValue = std::variant<bool, qint64, QString>;

struct SettingDeclaration
{
    QString key;
    SettingValue defaultValue;
};

enum class SettingSource {
    Default,
    Stored,
    Parent,
};

enum class SetSettingResult {
    Stored,
    UnknownKey,
    WrongType,
    SetByParent,
    // The settings file is unreadable or invalid; see GlobalSettings::reset().
    FileNotUsable,
    WriteFailed,
};

// Where the values a parent has set come from.
class ParentSettingsSource
{
public:
    virtual ~ParentSettingsSource() = default;
    // Returns nothing for settings the parent left open. Any value locks the
    // setting; one of the wrong type locks it at its default.
    virtual std::optional<SettingValue> value(const QString &key) const = 0;
};

class NoParentSettings final : public ParentSettingsSource
{
public:
    std::optional<SettingValue> value(const QString &key) const override;
};

// Settings shared by everyone on the computer.
class GlobalSettings
{
public:
    // Reads the file at path. The parent source must outlive this object.
    GlobalSettings(const QList<SettingDeclaration> &declarations, const QString &path,
                   const ParentSettingsSource &parent);

    // Anything but Ok or Missing means that no stored value applies.
    JsonFileStatus fileStatus() const { return m_file.status(); }

    // These return nothing for a key that was not declared.
    std::optional<SettingValue> value(const QString &key) const;
    std::optional<SettingSource> source(const QString &key) const;
    std::optional<SettingValue> defaultValue(const QString &key) const;

    SetSettingResult setValue(const QString &key, const SettingValue &value);

    // Replaces an unreadable or invalid file with an empty one.
    bool reset();

private:
    struct Effective
    {
        SettingValue value;
        SettingSource source;
    };

    std::optional<Effective> effective(const QString &key) const;
    std::optional<SettingValue> storedValue(const QString &key) const;

    QHash<QString, SettingValue> m_defaults;
    JsonFile m_file;
    const ParentSettingsSource &m_parent;
};

} // namespace wakaba
