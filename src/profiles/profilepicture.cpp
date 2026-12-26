// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profilepicture.h"

#include <QBuffer>
#include <QColorSpace>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>

#include <cstring>
#include <variant>

namespace wakaba {

namespace {

// 96 dots per inch. Without a value of our own, Qt writes the one of this screen.
constexpr int dotsPerMeter = 3780;

std::variant<QByteArray, PictureProblem> readFile(const QString &path)
{
    // Pipes and devices can go on forever.
    QFile file(path);
    if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly))
        return PictureProblem::Unreadable;
    const QByteArray bytes = file.read(ProfilePicture::largestFile + 1);
    if (file.error() != QFileDevice::NoError)
        return PictureProblem::Unreadable;
    if (bytes.size() > ProfilePicture::largestFile)
        return PictureProblem::TooLarge;
    return bytes;
}

// The largest square in the middle.
QRect middleOf(const QSize &size)
{
    const int side = qMin(size.width(), size.height());
    return {(size.width() - side) / 2, (size.height() - side) / 2, side, side};
}

bool hasTooManyPixels(const QSize &size)
{
    return qint64(size.width()) * size.height() > ProfilePicture::mostPixels;
}

std::variant<QImage, PictureProblem> decodeMiddle(QByteArray bytes)
{
    constexpr QSize wanted(ProfilePicture::side, ProfilePicture::side);
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    reader.setAutoTransform(true);

    // This only reads the header of the file. A few formats don't say their size there;
    // for those, the limit Qt has for the memory of a picture has to do until it is read.
    const QSize size = reader.size();
    if (hasTooManyPixels(size))
        return PictureProblem::TooLarge;
    if (!size.isEmpty()) {
        // The middle stays the middle when the picture is turned upright.
        reader.setClipRect(middleOf(size));
        reader.setScaledSize(wanted);
    }
    QImage image = reader.read();
    if (image.isNull())
        return PictureProblem::Unreadable;
    if (hasTooManyPixels(image.size()))
        return PictureProblem::TooLarge;
    if (image.size() != wanted) {
        image = image.copy(middleOf(image.size()))
                        .scaled(wanted, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    return image;
}

// A new image with the same colors, and without the texts, resolution and color
// profile an image can carry.
QImage withPixelsOnly(QImage image)
{
    const QColorSpace standard(QColorSpace::SRgb);
    if (image.colorSpace().isValid() && image.colorSpace() != standard)
        image.convertToColorSpace(standard);
    image.convertTo(QImage::Format_ARGB32);

    QImage result(image.size(), QImage::Format_ARGB32);
    result.setDotsPerMeterX(dotsPerMeter);
    result.setDotsPerMeterY(dotsPerMeter);
    for (int y = 0; y < image.height(); ++y)
        std::memcpy(result.scanLine(y), image.constScanLine(y), size_t(image.width()) * 4);
    return result;
}

std::optional<QByteArray> toPng(const QImage &image)
{
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    return image.save(&buffer, "PNG") ? std::optional(png) : std::nullopt;
}

std::variant<QByteArray, PictureProblem> pngFromFile(const QString &path)
{
    const auto bytes = readFile(path);
    if (const auto *problem = std::get_if<PictureProblem>(&bytes))
        return *problem;
    const auto image = decodeMiddle(std::get<QByteArray>(bytes));
    if (const auto *problem = std::get_if<PictureProblem>(&image))
        return *problem;
    const auto png = toPng(withPixelsOnly(std::get<QImage>(image)));
    if (!png)
        return PictureProblem::Unreadable;
    return *png;
}

} // namespace

std::optional<ProfilePicture> ProfilePicture::fromFile(const QString &path, PictureProblem *problem)
{
    const auto png = pngFromFile(path);
    const auto *found = std::get_if<PictureProblem>(&png);
    if (problem)
        *problem = found ? *found : PictureProblem::None;
    if (found)
        return std::nullopt;
    return ProfilePicture(std::get<QByteArray>(png));
}

} // namespace wakaba
