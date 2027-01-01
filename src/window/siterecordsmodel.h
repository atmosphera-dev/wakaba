// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "siterecords.h"

#include <QAbstractListModel>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

// One unlock's visible records. The owner retires it as soon as that unlock ends,
// even if its page is hidden. A retired instance is never reused after unlock.
class SiteRecordsModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Made for one unlocked profile")
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(int progress READ progress NOTIFY changed)
    // Those that are being forgotten, or whose turn is to come.
    Q_PROPERTY(QStringList forgettingSites READ forgettingSites NOTIFY changed)
    Q_PROPERTY(bool forgettingAll READ forgettingAll NOTIFY changed)
    Q_PROPERTY(QString chosenSite READ chosenSite WRITE choose NOTIFY changed)
    // While this is on, each row stays where it is, because the kid is about to click on one.
    Q_PROPERTY(bool held READ isHeld WRITE setHeld NOTIFY heldChanged)

public:
    enum Role {
        Site = Qt::UserRole + 1,
        LastVisit,
        ForgetDate,
        VisitedPages,
        CookieCount,
        StoredSize
    };
    Q_ENUM(Role)

    SiteRecordsModel(SiteRecords &records, const QUuid &profile, QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    bool active() const { return m_timer.isActive(); }
    void setActive(bool active);
    QString problem() const { return m_problem; }
    bool loading() const { return !m_retired && !m_loaded && m_problem.isEmpty(); }
    int progress() const { return m_progress; }
    QStringList forgettingSites() const;
    bool forgettingAll() const { return m_forgettingAll || m_waitingAll; }
    QString chosenSite() const { return m_chosen; }
    void choose(const QString &site);
    bool isHeld() const { return m_held; }
    void setHeld(bool held);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void forget(const QString &site);
    Q_INVOKABLE void forgetAll();
    Q_INVOKABLE void retire();

signals:
    void changed();
    void activeChanged();
    void heldChanged();

private:
    int rowOf(const QString &site) const;
    void replace(const QList<SiteRecord> &records);
    void readDetails();
    void invalidateDetails();
    void startForget(const QString &site, bool all);
    void finishForget(bool ok);
    void forgetNext();
    void removeAt(int row);

    SiteRecords &m_backend;
    const QUuid m_profile;
    QList<SiteRecord> m_records;
    QHash<QString, SiteRecordDetails> m_details;
    QTimer m_timer;
    QString m_problem;
    QString m_chosen;
    QString m_forgettingSite;
    bool m_forgettingAll = false;
    // Confirmed while another one is being forgotten.
    QStringList m_waiting;
    bool m_waitingAll = false;
    // Forgotten already, but their rows are still held.
    QStringList m_gone;
    bool m_held = false;
    int m_progress = 0; // ForgetQuestion.Progress
    int m_detailRequest = 0;
    int m_listRequest = 0;
    bool m_reading = false;
    bool m_readingDetails = false;
    bool m_retired = false;
    bool m_loaded = false;
};

} // namespace wakaba
