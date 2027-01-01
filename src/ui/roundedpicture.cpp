// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "roundedpicture.h"

#include <QBrush>
#include <QBuffer>
#include <QImageReader>
#include <QPainter>
#include <QQmlFile>

using namespace Qt::StringLiterals;

namespace wakaba {

QUrl pictureAddress(const QByteArray &png)
{
    return QUrl(u"data:image/png;base64,"_s + QString::fromLatin1(png.toBase64()));
}

QImage loadPicture(const QUrl &source, const QSize &size)
{
    if (size.isEmpty())
        return {};
    QBuffer bytes;
    QImageReader reader;
    if (source.scheme() == "data"_L1) {
        const QByteArray text = source.path(QUrl::FullyEncoded).toLatin1();
        if (!text.startsWith("image/png;base64,"))
            return {};
        bytes.setData(QByteArray::fromBase64(text.mid(text.indexOf(',') + 1)));
        reader.setDevice(&bytes);
    } else if (QQmlFile::isLocalFile(source)) {
        reader.setFileName(QQmlFile::urlToLocalFileOrQrc(source));
    } else {
        return {};
    }
    reader.setScaledSize(size);
    return reader.read();
}

RoundedPicture::RoundedPicture(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
}

void RoundedPicture::setSource(const QUrl &source)
{
    if (m_source == source)
        return;
    m_source = source;
    emit sourceChanged();
    update();
}

void RoundedPicture::setRadius(qreal radius)
{
    if (qFuzzyCompare(m_radius + 1, radius + 1))
        return;
    m_radius = radius;
    emit radiusChanged();
    update();
}

void RoundedPicture::setGrayscale(bool grayscale)
{
    if (m_grayscale == grayscale)
        return;
    m_grayscale = grayscale;
    emit grayscaleChanged();
    update();
}

// Leave room for the lock's black ink and white rim. Fade the picture
// itself, including any translucent edges, never the lock on top.
static void desaturate(QImage &image)
{
    image.convertTo(QImage::Format_ARGB32);
    for (int y = 0; y < image.height(); ++y) {
        auto *row = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const int gray = 50 + qRound(0.60 * qGray(row[x]));
            row[x] = qRgba(gray, gray, gray, qRound(0.78 * qAlpha(row[x])));
        }
    }
}

void RoundedPicture::paint(QPainter *painter)
{
    const qreal scale = painter->worldTransform().m11() * painter->device()->devicePixelRatioF();
    QImage image = loadPicture(m_source, (size() * scale).toSize());
    if (image.isNull())
        return;
    if (m_grayscale)
        desaturate(image);
    // A brush and not a clip, because clips have hard edges.
    QBrush brush(image);
    brush.setTransform(QTransform::fromScale(width() / image.width(), height() / image.height()));
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(brush);
    painter->drawRoundedRect(boundingRect(), m_radius, m_radius);
}

} // namespace wakaba
