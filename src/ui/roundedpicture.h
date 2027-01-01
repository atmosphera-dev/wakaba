// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QImage>
#include <QQuickPaintedItem>
#include <QUrl>
#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

// The address of a PNG picture that is in no file: the picture itself.
QUrl pictureAddress(const QByteArray &png);

// The picture at source, scaled to size (in pixels). Null when it can't be read.
QImage loadPicture(const QUrl &source, const QSize &size);

// A local picture with round corners.
class RoundedPicture : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(qreal radius READ radius WRITE setRadius NOTIFY radiusChanged)
    Q_PROPERTY(bool grayscale READ grayscale WRITE setGrayscale NOTIFY grayscaleChanged)

public:
    explicit RoundedPicture(QQuickItem *parent = nullptr);

    QUrl source() const { return m_source; }
    void setSource(const QUrl &source);
    qreal radius() const { return m_radius; }
    void setRadius(qreal radius);
    bool grayscale() const { return m_grayscale; }
    void setGrayscale(bool grayscale);

    void paint(QPainter *painter) override;

signals:
    void sourceChanged();
    void radiusChanged();
    void grayscaleChanged();

private:
    QUrl m_source;
    qreal m_radius = 0;
    bool m_grayscale = false;
};

} // namespace wakaba
