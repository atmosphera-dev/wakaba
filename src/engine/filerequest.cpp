// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "filerequest.h"

#include <algorithm>
#include <utility>

namespace wakaba {

QStringList namePatterns(const QStringList &extensions)
{
    // Anything else could break the list of patterns in the file dialog.
    const auto isPlain = [](const QString &extension) {
        return extension.size() > 1 && extension.startsWith(u'.')
                && std::ranges::all_of(extension, [](QChar c) {
                       return (c.unicode() < 0x80 && c.isLetterOrNumber()) || c == u'.' || c == u'-'
                               || c == u'_' || c == u'+';
                   });
    };
    QStringList result;
    for (const QString &list : extensions) {
        for (const QString &extension : list.split(u';', Qt::SkipEmptyParts)) {
            if (!isPlain(extension))
                continue;
            for (const QString &pattern :
                 {u'*' + extension.toLower(), u'*' + extension.toUpper()}) {
                if (!result.contains(pattern))
                    result << pattern;
            }
        }
    }
    return result;
}

FileRequest::FileRequest(QObject *parent) : QObject(parent) { }

FileRequest::~FileRequest()
{
    if (m_answer)
        std::exchange(m_answer, nullptr)({});
}

void FileRequest::choose(const QList<QUrl> &files)
{
    QStringList paths;
    for (const QUrl &file : files) {
        if (file.isLocalFile())
            paths << file.toLocalFile();
    }
    if (m_kind != Kind::Files && paths.size() > 1)
        paths = paths.first(1);
    finish(paths);
}

void FileRequest::cancel()
{
    finish({});
}

void FileRequest::ask(Kind kind, const QStringList &patterns, Answer answer)
{
    cancel();
    m_kind = kind;
    m_patterns = patterns;
    m_answer = std::move(answer);
    emit changed();
}

void FileRequest::finish(const QStringList &paths)
{
    const Answer answer = std::exchange(m_answer, nullptr);
    if (!answer)
        return;
    m_kind = Kind::None;
    m_patterns.clear();
    emit changed();
    answer(paths);
}

} // namespace wakaba
