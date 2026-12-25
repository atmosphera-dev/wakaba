// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QString>
#include <QUrl>

namespace wakaba {

using TabId = qint64;

// The tabs of one window or one profile, in memory only.
//
// While there are tabs, exactly one of them is active.
class TabListModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(qint64 activeTab READ activeTab NOTIFY activeTabChanged)

public:
    static constexpr TabId NoTab = 0;

    enum Role {
        IdRole = Qt::UserRole + 1,
        TitleRole,
        AddressRole,
        LoadingRole,
        // NoTab when the tab has no opener, or the opener was closed.
        OpenerRole,
    };
    Q_ENUM(Role)

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Adds a tab at the end. Only the first tab becomes active by itself.
    TabId append(const QUrl &address = {});
    // Adds a linked tab right after its opener. Returns NoTab if there is no such opener.
    TabId openLinked(TabId opener, const QUrl &address);

    // These return false when there is no such tab.
    bool close(TabId id);
    bool activate(TabId id);
    bool move(TabId id, int row);
    bool setTitle(TabId id, const QString &title);
    bool setAddress(TabId id, const QUrl &address);
    bool setLoading(TabId id, bool loading);

    void closeAll();

    TabId activeTab() const { return m_active; }
    // The row of a tab, or -1.
    int rowOf(TabId id) const;

signals:
    void activeTabChanged();

private:
    struct Tab
    {
        TabId id = NoTab;
        QString title;
        QUrl address;
        bool loading = false;
        TabId opener = NoTab;
    };

    TabId insert(int row, const QUrl &address, TabId opener);
    TabId neighborOf(int row) const;
    QList<int> clearOpener(TabId opener);
    template <typename T>
    bool setField(TabId id, T Tab::*field, const T &value, Role role);

    QList<Tab> m_tabs;
    TabId m_active = NoTab;
    TabId m_lastId = NoTab;
};

} // namespace wakaba
