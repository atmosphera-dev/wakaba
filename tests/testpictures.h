// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QBuffer>
#include <QByteArray>
#include <QColor>
#include <QImage>
#include <QString>
#include <QtEndian>

// Making picture files in tests.

// A picture with a color in each quarter: red and green above, blue and yellow
// below. What is outside the square in the middle is black.
inline QImage quarters(const QSize &size)
{
    QImage image(size, QImage::Format_RGB32);
    image.fill(Qt::black);
    const int side = qMin(size.width(), size.height());
    const int left = (size.width() - side) / 2;
    const int top = (size.height() - side) / 2;
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            const bool isRight = x >= side / 2;
            const QColor color = y < side / 2 ? (isRight ? Qt::green : Qt::red)
                                              : (isRight ? Qt::yellow : Qt::blue);
            image.setPixelColor(left + x, top + y, color);
        }
    }
    return image;
}

inline QByteArray encoded(const QImage &image, const char *format)
{
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, format);
    return bytes;
}

// The colors in the middle of each quarter, from left to right and top to bottom.
inline QList<QColor> quarterColors(const QImage &image)
{
    const int x = image.width() / 4;
    const int y = image.height() / 4;
    return {image.pixelColor(x, y), image.pixelColor(3 * x, y), image.pixelColor(x, 3 * y),
            image.pixelColor(3 * x, 3 * y)};
}

inline QByteArray bigEndian16(quint16 number)
{
    QByteArray bytes(2, 0);
    qToBigEndian(number, bytes.data());
    return bytes;
}

inline QByteArray bigEndian32(quint32 number)
{
    QByteArray bytes(4, 0);
    qToBigEndian(number, bytes.data());
    return bytes;
}

// Adds Exif data to a JPEG file: how the picture is turned, and the name of the camera.
inline QByteArray withExif(const QByteArray &jpeg, quint16 orientation, const QByteArray &camera)
{
    const QByteArray name = camera + '\0';
    // Two entries: camera (0x0110, text, after the entries) and orientation (0x0112, short).
    QByteArray tiff = "MM";
    tiff += bigEndian16(42) + bigEndian32(8) + bigEndian16(2);
    tiff += bigEndian16(0x0110) + bigEndian16(2) + bigEndian32(quint32(name.size()))
            + bigEndian32(38);
    tiff += bigEndian16(0x0112) + bigEndian16(3) + bigEndian32(1) + bigEndian16(orientation)
            + bigEndian16(0);
    tiff += bigEndian32(0) + name;
    const QByteArray exif = QByteArray("Exif\0\0", 6) + tiff;
    // Right after the two bytes every JPEG file starts with.
    return jpeg.first(2) + "\xff\xe1" + bigEndian16(quint16(exif.size() + 2)) + exif
            + jpeg.sliced(2);
}

// The start of a PNG file that says it is this large, up to where the pixels begin.
inline QByteArray pngHeader(quint32 width, quint32 height)
{
    const QByteArray ihdr =
            "IHDR" + bigEndian32(width) + bigEndian32(height) + QByteArray("\x08\x02\0\0\0", 5);
    quint32 crc = 0xffffffff;
    for (const char byte : ihdr) {
        crc ^= quint8(byte);
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (crc & 1 ? 0xedb88320 : 0);
    }
    return QByteArray("\x89PNG\r\n\x1a\n", 8) + bigEndian32(13) + ihdr + bigEndian32(~crc)
            + bigEndian32(100) + "IDAT\x78\x9c";
}
