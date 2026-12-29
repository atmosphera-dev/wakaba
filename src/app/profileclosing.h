// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QUuid>
#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

struct ProfileIdentity
{
    QUuid id;
    QString generation;

    bool operator==(const ProfileIdentity &) const = default;
};

// Coordinates consent and retirement without owning a view or a key. Every
// reply identifies the exact unlock generation and consent round.
class ProfileClosing : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("It belongs to the application profiles service.")
    Q_PROPERTY(Phase phase READ phase NOTIFY phaseChanged)
    Q_PROPERTY(bool closingWindow READ closingWindow NOTIFY phaseChanged)

public:
    enum Phase { Idle, Pages, Downloads, Prepared, Locking, Unfinished };
    Q_ENUM(Phase)
    enum class Goal { LockProfiles, CloseWindow };

    using QObject::QObject;

    Phase phase() const { return m_phase; }
    bool closingWindow() const { return m_goal == Goal::CloseWindow; }
    QString round() const { return QString::number(m_request); }
    bool request(QList<ProfileIdentity> profiles, Goal goal);
    void ownerRetired(const ProfileIdentity &profile);

    Q_INVOKABLE void pagesReady(const QString &id, const QString &generation, const QString &round);
    Q_INVOKABLE void downloadsReady(const QString &id, const QString &generation,
                                    const QString &round);
    Q_INVOKABLE void refused(const QString &id, const QString &generation, const QString &round);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void commit();
    Q_INVOKABLE void retry();
    Q_INVOKABLE void abandon();
    // A committed kid lock already has consent; a subsequent window close
    // joins its completion without pretending it can roll retirement back.
    Q_INVOKABLE bool closeWhenFinished();
    void lockAnswered(const ProfileIdentity &profile, bool locked);

signals:
    void phaseChanged();
    void pagesRequested(const QString &id, const QString &generation, const QString &round);
    void downloadsRequested(const QString &id, const QString &generation, const QString &round);
    void resetRequested(const QString &id, const QString &generation);
    void retirementRequested(const QString &id, const QString &generation);
    void lockRequested(const QString &id, const QString &generation);
    void prepared();
    void stayed();
    void unfinished();
    void finished();
    // The caller may close, but no successful lock is invented.
    void abandoned();

private:
    bool isCurrent(const QString &id, const QString &generation, const QString &round) const;
    void setPhase(Phase phase);
    void queueNext();
    void next();

    QList<ProfileIdentity> m_profiles;
    QSet<QUuid> m_locked;
    QSet<QUuid> m_failed;
    // No consent is possible after safety retirement, but locking still needs
    // its own acknowledgement. This is never a set of successfully locked keys.
    QSet<QUuid> m_retired;
    Phase m_phase = Idle;
    Goal m_goal = Goal::LockProfiles;
    qsizetype m_row = 0;
    quint64 m_request = 0;
    bool m_nextQueued = false;
    bool m_awaiting = false;
};

} // namespace wakaba
