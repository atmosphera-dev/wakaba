// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later
#include "savepublications.h"
#include <QRunnable>
#include <QThreadPool>
#include <utility>

namespace wakaba {

class PublicationReply : public QObject
{
    Q_OBJECT
signals:
    void completed(qint64 id, const wakaba::SavePublicationResult &result);
};

class PublicationJob : public QRunnable
{
public:
    PublicationJob(qint64 id, SaveTarget target, std::shared_ptr<std::atomic_bool> cancelled,
                   SaveCopyStep step, std::shared_ptr<PublicationReply> reply)
        : m_id(id),
          m_target(std::move(target)),
          m_cancelled(std::move(cancelled)),
          m_step(std::move(step)),
          m_reply(std::move(reply))
    {
    }

    void run() override
    {
        SavePublicationResult result;
        {
            // Finish and cleanup, including a potentially slow fsync, stay on this worker.
            SaveTarget target(std::move(m_target));
            result.problem = target.finish(m_cancelled.get(), m_step);
            result.path = target.path();
            result.retained = target.retainedPath();
            result.incomplete = target.incompletePath();
            // It may also be cancelled just after it failed. The user learns of a kept file.
            result.cancelled = !result.problem && !target.workingPath().isEmpty();
        }
        emit m_reply->completed(m_id, result);
    }

private:
    qint64 m_id;
    SaveTarget m_target;
    std::shared_ptr<std::atomic_bool> m_cancelled;
    SaveCopyStep m_step;
    std::shared_ptr<PublicationReply> m_reply;
};

SavePublications::SavePublications(SaveCopyStep step, QObject *parent)
    : QObject(parent), m_step(std::move(step))
{
    qRegisterMetaType<SavePublicationResult>();
}

SavePublications::~SavePublications()
{
    for (const auto &cancelled : std::as_const(m_running))
        cancelled->store(true);
}

void SavePublications::start(qint64 id, SaveTarget target)
{
    if (m_running.contains(id))
        return;
    auto cancelled = std::make_shared<std::atomic_bool>(false);
    m_running.insert(id, cancelled);
    auto reply = std::shared_ptr<PublicationReply>(
            new PublicationReply, [](PublicationReply *value) { value->deleteLater(); });
    connect(reply.get(), &PublicationReply::completed, this, &SavePublications::receive,
            Qt::QueuedConnection);
    auto *job = new PublicationJob(id, std::move(target), cancelled, m_step, std::move(reply));
    QThreadPool::globalInstance()->start(job);
}

bool SavePublications::cancel(qint64 id)
{
    if (const auto found = m_running.find(id); found != m_running.end()) {
        (*found)->store(true);
        return true;
    }
    return false;
}

void SavePublications::receive(qint64 id, const SavePublicationResult &result)
{
    if (!m_running.remove(id))
        return;
    emit finished(id, result);
}

} // namespace wakaba
#include "savepublications.moc"
