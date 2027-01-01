// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "listfiles.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QList>

#include <algorithm>
#include <atomic>
#include <future>
#include <optional>
#include <thread>
#include <vector>

namespace wakaba {

namespace {

constexpr auto dataFolder = "data/";
// More don't make it faster: by then the biggest file takes longest.
constexpr unsigned mostProcessors = 6;

struct ListedFile
{
    QByteArray checksum;
    QString path;
    qint64 size = 0;
};

bool isAsListed(const ListedFile &listed)
{
    QFile file(listed.path);
    QCryptographicHash hash(QCryptographicHash::Blake2b_256);
    return file.open(QIODevice::ReadOnly) && hash.addData(&file)
            && hash.result().toHex() == listed.checksum;
}

// The data in the lines of a B2SUMS, without what is only there for people to read.
std::optional<QList<ListedFile>> readLines(const QByteArray &sums, const QString &folder)
{
    QList<ListedFile> files;
    for (const QByteArray &line : sums.split('\n')) {
        const qsizetype gap = line.indexOf("  ");
        if (gap < 0)
            continue;
        const QByteArray name = line.sliced(gap + 2);
        if (!name.startsWith(dataFolder))
            continue;
        const QFileInfo info(folder + QLatin1Char('/') + QString::fromUtf8(name));
        if (!info.isFile())
            return std::nullopt;
        files.append({line.first(gap), info.filePath(), info.size()});
    }
    return files;
}

// On several processors, because the program waits for it.
bool areAsListed(QList<ListedFile> files)
{
    // The big ones first, so that no processor is left with one at the end.
    std::ranges::sort(files, std::ranges::greater(), &ListedFile::size);
    std::atomic<qsizetype> next = 0;
    std::atomic<bool> ok = true;
    const auto work = [&] {
        for (qsizetype i = next++; ok && i < files.size(); i = next++) {
            if (!isAsListed(files.at(i)))
                ok = false;
        }
    };
    std::vector<std::future<void>> helpers;
    for (unsigned i = 1; i < std::min(std::thread::hardware_concurrency(), mostProcessors); ++i)
        helpers.push_back(std::async(work));
    work();
    // One for which there was no thread does its work, which is none any more, here.
    for (const std::future<void> &helper : helpers)
        helper.wait();
    return ok;
}

} // namespace

QString usableLists(const QString &folder, const QByteArray &checksum)
{
    QFile file(folder + QStringLiteral("/B2SUMS"));
    if (checksum.isEmpty() || !file.open(QIODevice::ReadOnly))
        return {};
    const QByteArray sums = file.readAll();
    if (QCryptographicHash::hash(sums, QCryptographicHash::Sha256).toHex() != checksum)
        return {};
    const std::optional<QList<ListedFile>> files = readLines(sums, folder);
    if (!files || files->isEmpty() || !areAsListed(*files))
        return {};
    return folder + QLatin1Char('/') + QLatin1StringView(dataFolder).chopped(1);
}

QString usableListsBeside(const QString &program, const QByteArray &checksum)
{
    const QString actual = QFileInfo(program).canonicalFilePath();
    if (actual.isEmpty())
        return {};
    return usableLists(QFileInfo(actual).absolutePath() + QStringLiteral("/wakaba-lists"),
                       checksum);
}

} // namespace wakaba
