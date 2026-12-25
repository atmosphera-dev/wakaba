// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "tablistmodel.h"

namespace wakaba {

int TabListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_tabs.size());
}

QVariant TabListModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};

    const Tab &tab = m_tabs.at(index.row());
    switch (role) {
    case IdRole:
        return tab.id;
    case TitleRole:
        return tab.title;
    case AddressRole:
        return tab.address;
    case LoadingRole:
        return tab.loading;
    case OpenerRole:
        return tab.opener;
    }
    return {};
}

QHash<int, QByteArray> TabListModel::roleNames() const
{
    return {
            {IdRole, "tabId"},        {TitleRole, "title"},     {AddressRole, "address"},
            {LoadingRole, "loading"}, {OpenerRole, "openerId"},
    };
}

TabId TabListModel::append(const QUrl &address)
{
    return insert(int(m_tabs.size()), address, NoTab);
}

TabId TabListModel::openLinked(TabId opener, const QUrl &address)
{
    const int row = rowOf(opener);
    return row < 0 ? NoTab : insert(row + 1, address, opener);
}

bool TabListModel::close(TabId id)
{
    const int row = rowOf(id);
    if (row < 0)
        return false;

    const bool wasActive = id == m_active;
    beginRemoveRows({}, row, row);
    if (wasActive)
        m_active = neighborOf(row);
    m_tabs.removeAt(row);
    const QList<int> unlinked = clearOpener(id);
    endRemoveRows();

    for (const int child : unlinked)
        emit dataChanged(index(child), index(child), {OpenerRole});
    if (wasActive)
        emit activeTabChanged();
    return true;
}

bool TabListModel::activate(TabId id)
{
    if (rowOf(id) < 0)
        return false;
    if (id != m_active) {
        m_active = id;
        emit activeTabChanged();
    }
    return true;
}

bool TabListModel::move(TabId id, int row)
{
    const int from = rowOf(id);
    if (from < 0 || row < 0 || row >= m_tabs.size())
        return false;
    if (from == row)
        return true;

    // Qt wants the row to insert before, counted while the tab is still in place.
    beginMoveRows({}, from, from, {}, row > from ? row + 1 : row);
    m_tabs.move(from, row);
    endMoveRows();
    return true;
}

bool TabListModel::setTitle(TabId id, const QString &title)
{
    return setField(id, &Tab::title, title, TitleRole);
}

bool TabListModel::setAddress(TabId id, const QUrl &address)
{
    return setField(id, &Tab::address, address, AddressRole);
}

bool TabListModel::setLoading(TabId id, bool loading)
{
    return setField(id, &Tab::loading, loading, LoadingRole);
}

void TabListModel::closeAll()
{
    if (m_tabs.isEmpty())
        return;
    beginRemoveRows({}, 0, int(m_tabs.size()) - 1);
    m_tabs.clear();
    m_active = NoTab;
    endRemoveRows();
    emit activeTabChanged();
}

int TabListModel::rowOf(TabId id) const
{
    for (int row = 0; row < m_tabs.size(); ++row) {
        if (m_tabs.at(row).id == id)
            return row;
    }
    return -1;
}

TabId TabListModel::insert(int row, const QUrl &address, TabId opener)
{
    const TabId id = ++m_lastId;
    const bool isFirst = m_tabs.isEmpty();
    beginInsertRows({}, row, row);
    m_tabs.insert(row, Tab{.id = id, .title = {}, .address = address, .opener = opener});
    if (isFirst)
        m_active = id;
    endInsertRows();
    if (isFirst)
        emit activeTabChanged();
    return id;
}

// The tab to activate when the one at row closes: the next, or the previous for the last.
TabId TabListModel::neighborOf(int row) const
{
    if (row + 1 < m_tabs.size())
        return m_tabs.at(row + 1).id;
    return row > 0 ? m_tabs.at(row - 1).id : NoTab;
}

// Returns the rows that were linked to opener.
QList<int> TabListModel::clearOpener(TabId opener)
{
    QList<int> rows;
    for (int row = 0; row < m_tabs.size(); ++row) {
        if (m_tabs.at(row).opener == opener) {
            m_tabs[row].opener = NoTab;
            rows.append(row);
        }
    }
    return rows;
}

template <typename T>
bool TabListModel::setField(TabId id, T Tab::*field, const T &value, Role role)
{
    const int row = rowOf(id);
    if (row < 0)
        return false;
    if (m_tabs.at(row).*field != value) {
        m_tabs[row].*field = value;
        emit dataChanged(index(row), index(row), {int(role)});
    }
    return true;
}

} // namespace wakaba
