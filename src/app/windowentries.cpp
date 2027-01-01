// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "windowentries.h"

#include "idtext.h"

#include <algorithm>

namespace wakaba {

WindowEntries::WindowEntries(OpenEntries &entries, QObject *parent)
    : QAbstractListModel(parent), m_entries(entries)
{
    m_window = m_entries.addWindow();
    m_rows = m_entries.inWindow(m_window);
    connect(&m_entries, &OpenEntries::opened, this, &WindowEntries::add);
    connect(&m_entries, &OpenEntries::ending, this, [this](const Entry &entry) {
        if (entry.window == m_window)
            emit retiring(entry.id);
    });
    connect(&m_entries, &OpenEntries::ended, this, &WindowEntries::remove);
    connect(&m_entries, &OpenEntries::available, this, [this](const QUuid &profile) {
        if (m_kind == EntryKind::Profile && profile == m_profile)
            openSelected();
    });
    connect(&m_entries, &OpenEntries::removed, this, &WindowEntries::forgetProfile);
}

WindowEntries::~WindowEntries()
{
    // Whoever shows the rows is gone already, or is going.
    disconnect(&m_entries, nullptr, this, nullptr);
    m_entries.removeWindow(m_window);
}

QString WindowEntries::profileId() const
{
    return m_profile.isNull() ? QString() : idToText(m_profile);
}

EntryId WindowEntries::selectedEntry() const
{
    const auto found = std::find_if(m_rows.cbegin(), m_rows.cend(),
                                    [this](const Entry &entry) { return isSelected(entry); });
    return found == m_rows.cend() ? 0 : found->id;
}

void WindowEntries::select(EntryKind kind, const QUuid &profile)
{
    if ((kind == EntryKind::Profile) == profile.isNull())
        return;
    const Place place{kind, profile};
    const bool isForgotten =
            m_links.removeIf([&](const Waiting &one) { return one.place != place; }) > 0;
    change(place);
    if (isForgotten)
        emit linkWaitingChanged();
}

void WindowEntries::show(const Place &place)
{
    if ((place.kind == EntryKind::Profile) != place.profile.isNull())
        change(place);
}

void WindowEntries::change(const Place &place)
{
    const bool isOther = place != selected();
    m_kind = place.kind;
    m_profile = place.profile;
    const EntryId before = selectedEntry();
    openSelected();
    // Otherwise the new row has said it.
    if (isOther && before == selectedEntry())
        emit selectionChanged();
}

void WindowEntries::openLink(Kind kind, const QUuid &profile, const QUrl &address)
{
    select(EntryKind(kind), profile);
    // There may be no such profile any more.
    if (m_kind == EntryKind(kind) && m_profile == profile)
        addLink(address);
}

void WindowEntries::addLink(const QUrl &address, const QUrl &otherwise, const QString &notAnAddress,
                            qint64 started)
{
    const StartAddress link{
            .address = {address, otherwise}, .notAnAddress = notAnAddress, .started = started};
    if (link.isEmpty())
        return;
    m_links.append({selected(), link});
    emit linkWaitingChanged();
}

void WindowEntries::openLinks()
{
    if (!selectedEntry())
        return;
    const auto waiting = m_links;
    const Place place = selected();
    forgetLinks();
    for (const auto &[wanted, link] : waiting) {
        if (wanted == place)
            emit linkOpened(link.address.first, link.address.otherwise, link.notAnAddress,
                            link.started);
    }
}

bool WindowEntries::isLinkWaiting() const
{
    return std::any_of(m_links.begin(), m_links.end(),
                       [this](const Waiting &one) { return one.place == selected(); });
}

void WindowEntries::forgetLinks()
{
    if (m_links.removeIf([this](const Waiting &one) { return one.place == selected(); }) > 0)
        emit linkWaitingChanged();
}

void WindowEntries::show(qint64 entry)
{
    if (const int row = rowOf(entry); row >= 0)
        select(m_rows.at(row).kind, m_rows.at(row).profile);
}

void WindowEntries::openProfile(const QUuid &id)
{
    m_entries.open(m_window, EntryKind::Profile, id);
}

void WindowEntries::openSelected()
{
    m_entries.open(m_window, m_kind, m_profile);
}

int WindowEntries::rowOf(EntryId id) const
{
    const auto found = std::find_if(m_rows.cbegin(), m_rows.cend(),
                                    [id](const Entry &entry) { return entry.id == id; });
    return found == m_rows.cend() ? -1 : int(found - m_rows.cbegin());
}

bool WindowEntries::isSelected(const Entry &entry) const
{
    return entry.kind == m_kind && entry.profile == m_profile;
}

void WindowEntries::add(const Entry &entry)
{
    if (entry.window != m_window)
        return;
    const int row = rowCount();
    beginInsertRows({}, row, row);
    m_rows.append(entry);
    endInsertRows();
    if (isSelected(entry))
        emit selectionChanged();
}

void WindowEntries::remove(const Entry &entry, OpenEntries::End how)
{
    const int row = rowOf(entry.id);
    if (row < 0)
        return;
    const bool wasSelected = isSelected(entry);
    beginRemoveRows({}, row, row);
    m_rows.removeAt(row);
    endRemoveRows();
    // The lock page says why a profile was locked. What the kid closed has nothing to say.
    if (wasSelected && how == OpenEntries::End::Closed && entry.kind != EntryKind::NoProfile)
        selectNoProfile();
    else if (wasSelected)
        emit selectionChanged();
}

void WindowEntries::forgetProfile(const QUuid &profile)
{
    const Place place{EntryKind::Profile, profile};
    const bool isForgotten =
            m_links.removeIf([&](const Waiting &one) { return one.place == place; }) > 0;
    if (selected() == place)
        change({});
    if (isForgotten)
        emit linkWaitingChanged();
}

BrowsingContext *WindowEntries::usedContext() const
{
    const int row = m_kind == EntryKind::Profile ? selectedRow() : -1;
    return row < 0 ? nullptr : m_rows.at(row).context.data();
}

void WindowEntries::noteActivity()
{
    if (BrowsingContext *context = usedContext())
        context->noteActivity();
}

int WindowEntries::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant WindowEntries::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};
    const Entry &entry = m_rows.at(index.row());
    switch (role) {
    case EntryIdRole:
        return entry.id;
    case KindRole:
        return Kind(entry.kind);
    case ProfileIdRole:
        return entry.profile.isNull() ? QString() : idToText(entry.profile);
    case ContextRole:
        return QVariant::fromValue(entry.context.data());
    }
    return {};
}

QHash<int, QByteArray> WindowEntries::roleNames() const
{
    return {{EntryIdRole, "entryId"},
            {KindRole, "kind"},
            {ProfileIdRole, "profileId"},
            {ContextRole, "context"}};
}

} // namespace wakaba
