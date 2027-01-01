// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QJsonObject>
#include <QString>

#include <functional>

namespace wakaba {

enum class JsonFileStatus {
    Ok,
    // There is no file yet; the first write creates it.
    Missing,
    Unreadable,
    Invalid,
};

enum class JsonWriteResult {
    Written,
    // The existing file is unreadable or invalid and was left alone.
    Refused,
    Failed,
};

// A JSON object stored in a file. A file that cannot be used is never
// overwritten, except by reset().
class JsonFile
{
public:
    // Decides whether an object read from the file is one the owner understands.
    using Validator = std::function<bool(const QJsonObject &)>;

    // Reads the file.
    explicit JsonFile(QString path, Validator validator = {});

    JsonFileStatus status() const { return m_status; }
    bool isUsable() const;
    // The content last read or written; empty unless the status is Ok.
    QJsonObject content() const { return m_content; }

    // Applies change to what is in the file now, and writes the result.
    JsonWriteResult update(const std::function<void(QJsonObject &)> &change);

    // Replaces a file that cannot be used. Refused if the file is usable.
    JsonWriteResult reset(const QJsonObject &content);

private:
    void read();
    JsonWriteResult write(const QJsonObject &content);

    QString m_path;
    Validator m_validator;
    JsonFileStatus m_status = JsonFileStatus::Missing;
    QJsonObject m_content;
};

} // namespace wakaba
