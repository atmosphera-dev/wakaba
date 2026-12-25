// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "windowlayout.h"

#include <QJsonArray>
#include <QJsonValue>
#include <QSet>

#include <algorithm>
#include <limits>
#include <optional>

using namespace Qt::StringLiterals;

namespace wakaba {

namespace {

constexpr int formatVersion = 1;

struct KindName
{
    WindowKind kind;
    QLatin1StringView name;
};

constexpr KindName kindNames[] = {
        {WindowKind::Profiles, "profiles"_L1},
        {WindowKind::Guest, "guest"_L1},
        {WindowKind::NoProfile, "no-profile"_L1},
};

QString kindToName(WindowKind kind)
{
    const auto found = std::find_if(std::begin(kindNames), std::end(kindNames),
                                    [&](const KindName &entry) { return entry.kind == kind; });
    Q_ASSERT(found != std::end(kindNames));
    return found->name;
}

std::optional<WindowKind> kindFromName(const QString &name)
{
    const auto found = std::find_if(std::begin(kindNames), std::end(kindNames),
                                    [&](const KindName &entry) { return entry.name == name; });
    return found == std::end(kindNames) ? std::nullopt : std::optional(found->kind);
}

QString idToText(const QUuid &id)
{
    return id.toString(QUuid::WithoutBraces);
}

std::optional<QUuid> idFromJson(const QJsonValue &json)
{
    const QUuid id = QUuid::fromString(json.toString());
    // Reading ids is lenient, so compare to refuse other spellings.
    return !id.isNull() && idToText(id) == json.toString() ? std::optional(id) : std::nullopt;
}

std::optional<int> intFromJson(const QJsonValue &json)
{
    constexpr qint64 invalid = std::numeric_limits<qint64>::max();
    const qint64 value = json.toInteger(invalid);
    if (value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max())
        return std::nullopt;
    return int(value);
}

QJsonObject geometryToJson(const QRect &geometry)
{
    return {
            {"x"_L1, geometry.x()},
            {"y"_L1, geometry.y()},
            {"width"_L1, geometry.width()},
            {"height"_L1, geometry.height()},
    };
}

std::optional<QRect> geometryFromJson(const QJsonValue &json)
{
    const std::optional<int> x = intFromJson(json["x"_L1]);
    const std::optional<int> y = intFromJson(json["y"_L1]);
    const std::optional<int> width = intFromJson(json["width"_L1]);
    const std::optional<int> height = intFromJson(json["height"_L1]);
    if (!x || !y || !width || !height)
        return std::nullopt;
    // QRect stores the far corner, which has to fit in an int as well.
    constexpr qint64 max = std::numeric_limits<int>::max();
    if (qint64(*x) + *width > max || qint64(*y) + *height > max)
        return std::nullopt;
    if (*width <= 0 || *height <= 0)
        return std::nullopt;
    return QRect(*x, *y, *width, *height);
}

QJsonObject windowToJson(const WindowState &window)
{
    QJsonObject json{
            {"kind"_L1, kindToName(window.kind)},
            {"geometry"_L1, geometryToJson(window.geometry)},
            {"maximized"_L1, window.maximized},
    };
    if (window.kind == WindowKind::Profiles) {
        QJsonArray profiles;
        for (const QUuid &id : window.profiles)
            profiles.append(idToText(id));
        json.insert("profiles"_L1, profiles);
        if (!window.selectedProfile.isNull())
            json.insert("selectedProfile"_L1, idToText(window.selectedProfile));
    }
    return json;
}

std::optional<QList<QUuid>> profilesFromJson(const QJsonValue &json)
{
    if (!json.isArray())
        return std::nullopt;
    QList<QUuid> profiles;
    for (const QJsonValue item : json.toArray()) {
        const std::optional<QUuid> id = idFromJson(item);
        if (!id)
            return std::nullopt;
        profiles.append(*id);
    }
    return profiles;
}

std::optional<WindowState> windowFromJson(const QJsonValue &json)
{
    const std::optional<WindowKind> kind = kindFromName(json["kind"_L1].toString());
    const std::optional<QRect> geometry = geometryFromJson(json["geometry"_L1]);
    const QJsonValue maximized = json["maximized"_L1];
    if (!kind || !geometry || !maximized.isBool())
        return std::nullopt;

    WindowState window{*kind, *geometry, maximized.toBool(), {}, {}};
    if (window.kind == WindowKind::Profiles) {
        const std::optional<QList<QUuid>> profiles = profilesFromJson(json["profiles"_L1]);
        if (!profiles)
            return std::nullopt;
        window.profiles = *profiles;
        const QJsonValue selected = json["selectedProfile"_L1];
        if (!selected.isUndefined()) {
            const std::optional<QUuid> id = idFromJson(selected);
            if (!id)
                return std::nullopt;
            window.selectedProfile = *id;
        }
    }
    return isValidWindowState(window) ? std::optional(window) : std::nullopt;
}

QJsonObject layoutToJson(const QList<WindowState> &windows)
{
    QJsonArray array;
    for (const WindowState &window : windows)
        array.append(windowToJson(window));
    return {{"version"_L1, formatVersion}, {"windows"_L1, array}};
}

std::optional<QList<WindowState>> layoutFromJson(const QJsonObject &json)
{
    const QJsonValue array = json.value("windows"_L1);
    if (json.value("version"_L1) != QJsonValue(formatVersion) || !array.isArray())
        return std::nullopt;
    QList<WindowState> windows;
    for (const QJsonValue item : array.toArray()) {
        const std::optional<WindowState> window = windowFromJson(item);
        if (!window)
            return std::nullopt;
        windows.append(*window);
    }
    return windows;
}

} // namespace

bool isValidWindowState(const WindowState &window)
{
    if (!window.geometry.isValid())
        return false;
    if (window.kind != WindowKind::Profiles)
        return window.profiles.isEmpty() && window.selectedProfile.isNull();

    const QSet<QUuid> unique(window.profiles.begin(), window.profiles.end());
    return unique.size() == window.profiles.size() && !unique.contains(QUuid())
            && (window.selectedProfile.isNull() || unique.contains(window.selectedProfile));
}

WindowLayout::WindowLayout(const QString &path)
    : m_file(path, [](const QJsonObject &json) { return layoutFromJson(json).has_value(); })
{
}

QList<WindowState> WindowLayout::windows() const
{
    return layoutFromJson(m_file.content()).value_or(QList<WindowState>());
}

WindowLayout::SaveResult WindowLayout::save(const QList<WindowState> &windows)
{
    if (!std::all_of(windows.begin(), windows.end(), isValidWindowState))
        return SaveResult::InvalidWindow;

    switch (m_file.update([&](QJsonObject &content) { content = layoutToJson(windows); })) {
    case JsonWriteResult::Written:
        return SaveResult::Saved;
    case JsonWriteResult::Refused:
        return SaveResult::FileNotUsable;
    case JsonWriteResult::Failed:
        break;
    }
    return SaveResult::WriteFailed;
}

bool WindowLayout::reset()
{
    return m_file.reset(layoutToJson({})) == JsonWriteResult::Written;
}

} // namespace wakaba
