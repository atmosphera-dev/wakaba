// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

namespace wakaba {

// A text or the value of an attribute, as it is written in HTML: "&amp;" for "&", and the like.
// What doesn't change in it stays as somebody wrote it.
class WrittenText
{
public:
    enum Kind {
        Text,
        // In a <style> and the like: nothing stands for something else.
        Raw,
        InDoubleQuotes,
        InSingleQuotes,
        WithoutQuotes,
    };

    // Takes UTF-8, without quotes around it.
    WrittenText(const QByteArray &written, Kind kind);

    // What it says.
    QString value() const;
    // How to write this instead.
    QByteArray withValue(const QString &value) const;

    static bool worksWithoutQuotes(const QString &value);
    // With the quotes.
    static QByteArray quoted(const QString &value);

private:
    struct Part
    {
        qsizetype from;
        qsizetype to;
        QString text;
        // An "&" that means itself, or a name without ";". What follows could become part of it.
        bool open = false;
    };

    static QByteArray escaped(const QString &value, Kind kind);

    QByteArray m_written;
    Kind m_kind;
    QList<Part> m_parts;
};

} // namespace wakaba
