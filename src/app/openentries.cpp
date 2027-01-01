// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "openentries.h"

#include "contexts.h"

#include <algorithm>
#include <utility>

namespace wakaba {

namespace {

template <typename Condition>
QList<Entry> those(const QList<Entry> &entries, Condition condition)
{
    QList<Entry> result;
    std::copy_if(entries.begin(), entries.end(), std::back_inserter(result), condition);
    return result;
}

} // namespace

OpenEntries::OpenEntries(EntryContexts contexts, QObject *parent)
    : QObject(parent), m_contexts(std::move(contexts))
{
}

WindowId OpenEntries::addWindow()
{
    const WindowId window = ++m_last;
    m_windows.append(window);
    open(window, EntryKind::NoProfile);
    return window;
}

void OpenEntries::removeWindow(WindowId window)
{
    // Nothing can be opened in it from here on.
    if (m_windows.removeOne(window))
        take(inWindow(window), End::Closed);
}

EntryId OpenEntries::open(WindowId window, EntryKind kind, const QUuid &profile)
{
    if (!m_windows.contains(window) || (kind == EntryKind::Profile) == profile.isNull())
        return 0;
    const auto found = std::find_if(m_entries.cbegin(), m_entries.cend(), [&](const Entry &entry) {
        return entry.window == window && entry.kind == kind && entry.profile == profile;
    });
    if (found != m_entries.cend())
        return found->id;

    BrowsingContext *context = kind == EntryKind::Profile ? m_contexts.profile(profile)
            : kind == EntryKind::Guest                    ? m_contexts.guest()
                                                          : m_contexts.noProfile();
    if (!context)
        return 0;
    const Entry entry{++m_last, window, kind, profile, context};
    m_entries.append(entry);
    // That of a profile belongs to its unlock.
    if (kind != EntryKind::Profile)
        context->endWith(m_ends[entry.id] = new QObject(this));
    emit opened(entry);
    return entry.id;
}

void OpenEntries::end(const QList<EntryId> &entries, End how)
{
    take(those(m_entries,
               [&](const Entry &entry) {
                   return entry.kind != EntryKind::NoProfile && entries.contains(entry.id);
               }),
         how);
}

void OpenEntries::take(const QList<Entry> &entries, End how)
{
    for (const Entry &entry : entries)
        emit ending(entry);
    m_entries.removeIf([&](const Entry &entry) {
        return std::any_of(entries.begin(), entries.end(),
                           [&](const Entry &gone) { return gone.id == entry.id; });
    });
    for (const Entry &entry : entries) {
        emit ended(entry, how);
        // Later than its page views, which whoever shows the entries has just let go of.
        if (QObject *end = m_ends.take(entry.id))
            end->deleteLater();
    }
}

void OpenEntries::profileChanged(const QUuid &profile)
{
    const BrowsingContext *now = m_contexts.profile(profile);
    // A new unlock has a new context, so what was open before is not open in it.
    take(those(m_entries,
               [&](const Entry &entry) {
                   return entry.profile == profile && entry.kind == EntryKind::Profile
                           && (!now || entry.context != now);
               }),
         End::Locked);
    if (now)
        emit available(profile);
}

void OpenEntries::profileRemoved(const QUuid &profile)
{
    take(ofProfile(profile), End::Closed);
    emit removed(profile);
}

const Entry *OpenEntries::entry(EntryId id) const
{
    const auto found = std::find_if(m_entries.cbegin(), m_entries.cend(),
                                    [&](const Entry &entry) { return entry.id == id; });
    return found == m_entries.cend() ? nullptr : &*found;
}

QList<Entry> OpenEntries::inWindow(WindowId window) const
{
    return those(m_entries, [&](const Entry &entry) { return entry.window == window; });
}

QList<Entry> OpenEntries::ofProfile(const QUuid &profile) const
{
    return those(m_entries, [&](const Entry &entry) {
        return entry.kind == EntryKind::Profile && entry.profile == profile;
    });
}

} // namespace wakaba
