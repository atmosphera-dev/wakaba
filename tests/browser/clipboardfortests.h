// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "browserfortests.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QImage>
#include <QProcess>
#include <QTemporaryFile>
#include <QTest>

#include <optional>

// Copying and pasting with other programs, and what clipboard.html tells about it.
namespace wakaba {

using namespace Qt::StringLiterals;

// Runs a program while this one goes on working: it has to answer when the
// other one pastes. Nothing is returned when the program failed.
inline std::optional<QByteArray> run(const QString &program, const QStringList &arguments,
                                     const QByteArray &input = {}, bool reads = true)
{
    QProcess process;
    // Never a pipe to this process. Programs that hold a clipboard stay in the
    // background and would keep it open, and Qt can't empty it while it waits
    // for the same program to read a large content.
    QTemporaryFile output;
    if (!output.open())
        return std::nullopt;
    process.setStandardOutputFile(reads ? output.fileName() : QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(program, arguments);
    process.write(input);
    process.closeWriteChannel();
    if (!QTest::qWaitFor([&] { return process.state() == QProcess::NotRunning; }, patience)
        || process.exitCode() != 0)
        return std::nullopt;
    QFile written(output.fileName());
    return written.open(QIODevice::ReadOnly) ? std::optional(written.readAll()) : std::nullopt;
}

struct Desktop
{
    const char *name;
    // The name of the format is added to these.
    QString copyProgram;
    QStringList copyArguments;
    QString pasteProgram;
    QStringList pasteArguments;

    bool copy(const QString &type, const QByteArray &data) const
    {
        return run(copyProgram, copyArguments + QStringList{type}, data, false).has_value();
    }
    QByteArray paste(const QString &type) const
    {
        return run(pasteProgram, pasteArguments + QStringList{type}).value_or("(nothing)");
    }
};

inline const Desktop wayland{"Wayland", u"wl-copy"_s, {u"-t"_s}, u"wl-paste"_s, {u"-n"_s, u"-t"_s}};
inline const Desktop x11{"X11",
                         u"xclip"_s,
                         {u"-selection"_s, u"clipboard"_s, u"-i"_s, u"-t"_s},
                         u"xclip"_s,
                         {u"-selection"_s, u"clipboard"_s, u"-o"_s, u"-t"_s}};

// The name that both kinds of programs use.
inline QString plainText(const Desktop &desktop)
{
    return &desktop == &x11 ? u"UTF8_STRING"_s : u"text/plain;charset=utf-8"_s;
}

inline QByteArray picture(const QColor &color)
{
    QImage image(50, 30, QImage::Format_RGB32);
    image.fill(color);
    QByteArray data;
    QBuffer buffer(&data);
    image.save(&buffer, "PNG");
    return data;
}

// What clipboard.html says when this was pasted into it.
inline QString pasted(const QString &kind, const QByteArray &data)
{
    return u"pasted %1 %2 %3"_s.arg(kind)
            .arg(data.size())
            .arg(QLatin1StringView(
                    QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()));
}

} // namespace wakaba
