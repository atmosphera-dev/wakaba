// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "savetarget.h"
#include <QObject>
#include <QHash>

namespace wakaba {

struct SavePublicationResult
{
    QString path;
    QString retained;
    QString incomplete;
    std::optional<SaveProblem> problem;
    bool cancelled = false;
};

class SavePublications : public QObject
{
    Q_OBJECT
public:
    explicit SavePublications(SaveCopyStep step = {}, QObject *parent = nullptr);
    ~SavePublications() override;
    void start(qint64 id, SaveTarget target);
    bool cancel(qint64 id);

signals:
    void finished(qint64 id, const wakaba::SavePublicationResult &result);

private:
    void receive(qint64 id, const SavePublicationResult &result);
    QHash<qint64, std::shared_ptr<std::atomic_bool>> m_running;
    SaveCopyStep m_step;
};

} // namespace wakaba
Q_DECLARE_METATYPE(wakaba::SavePublicationResult)
