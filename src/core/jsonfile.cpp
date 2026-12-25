// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "jsonfile.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>

#include <utility>

namespace wakaba {

JsonFile::JsonFile(QString path, Validator validator)
    : m_path(std::move(path)), m_validator(std::move(validator))
{
    read();
}

bool JsonFile::isUsable() const
{
    return m_status == JsonFileStatus::Ok || m_status == JsonFileStatus::Missing;
}

JsonWriteResult JsonFile::update(const std::function<void(QJsonObject &)> &change)
{
    // Someone else may have changed the file since it was last read.
    read();
    if (!isUsable())
        return JsonWriteResult::Refused;
    QJsonObject content = m_content;
    change(content);
    return write(content);
}

JsonWriteResult JsonFile::reset(const QJsonObject &content)
{
    read();
    return isUsable() ? JsonWriteResult::Refused : write(content);
}

void JsonFile::read()
{
    m_content = {};

    const QFileInfo info(m_path);
    if (!info.exists() && !info.isSymLink()) {
        m_status = JsonFileStatus::Missing;
        return;
    }

    QFile file(m_path);
    if (!file.open(QIODevice::ReadOnly)) {
        m_status = JsonFileStatus::Unreadable;
        return;
    }
    const QByteArray bytes = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        m_status = JsonFileStatus::Unreadable;
        return;
    }

    const QJsonDocument document = QJsonDocument::fromJson(bytes);
    if (!document.isObject() || (m_validator && !m_validator(document.object()))) {
        m_status = JsonFileStatus::Invalid;
        return;
    }
    m_status = JsonFileStatus::Ok;
    m_content = document.object();
}

JsonWriteResult JsonFile::write(const QJsonObject &content)
{
    if (!QDir().mkpath(QFileInfo(m_path).absolutePath()))
        return JsonWriteResult::Failed;
    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly))
        return JsonWriteResult::Failed;
    file.write(QJsonDocument(content).toJson());
    if (!file.commit())
        return JsonWriteResult::Failed;
    m_status = JsonFileStatus::Ok;
    m_content = content;
    return JsonWriteResult::Written;
}

} // namespace wakaba
