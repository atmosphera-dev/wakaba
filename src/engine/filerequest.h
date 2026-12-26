// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QtQmlIntegration/qqmlintegration.h>

#include <functional>

namespace wakaba {

// The file names that fit what a page accepts, for example *.png. extensions has a list
// like ".png;.jpg" for each kind of file. Cameras write them in capitals, too.
QStringList namePatterns(const QStringList &extensions);

// A page's wish to get files from the computer, after a click on its button. Which files
// it gets is up to the kid; it learns nothing about the others.
class FileRequest : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Belongs to a page view")
    Q_PROPERTY(Kind kind READ kind NOTIFY changed)
    // Empty when every file fits.
    Q_PROPERTY(QStringList patterns READ patterns NOTIFY changed)

public:
    enum class Kind {
        None,
        File,
        Files,
    };
    Q_ENUM(Kind)

    // Called once. Nothing means cancelled.
    using Answer = std::function<void(const QStringList &paths)>;

    explicit FileRequest(QObject *parent = nullptr);
    ~FileRequest() override;

    Kind kind() const { return m_kind; }
    QStringList patterns() const { return m_patterns; }

    Q_INVOKABLE void choose(const QList<QUrl> &files);
    Q_INVOKABLE void cancel();

    void ask(Kind kind, const QStringList &patterns, Answer answer);

signals:
    void changed();

private:
    void finish(const QStringList &paths);

    Kind m_kind = Kind::None;
    QStringList m_patterns;
    Answer m_answer;
};

} // namespace wakaba
