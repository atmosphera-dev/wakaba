// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "roundedpicture.h"

#include <QBrush>
#include <QImageReader>
#include <QPainter>
#include <QQmlFile>

namespace wakaba {

QImage loadPicture(const QUrl &source, const QSize &size)
{
    if (size.isEmpty() || !QQmlFile::isLocalFile(source))
        return {};
    QImageReader reader(QQmlFile::urlToLocalFileOrQrc(source));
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

void RoundedPicture::paint(QPainter *painter)
{
    const qreal scale = painter->worldTransform().m11() * painter->device()->devicePixelRatioF();
    const QImage image = loadPicture(m_source, (size() * scale).toSize());
    if (image.isNull())
        return;
    // A brush and not a clip, because clips have hard edges.
    QBrush brush(image);
    brush.setTransform(QTransform::fromScale(width() / image.width(), height() / image.height()));
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(brush);
    painter->drawRoundedRect(boundingRect(), m_radius, m_radius);
}

} // namespace wakaba
