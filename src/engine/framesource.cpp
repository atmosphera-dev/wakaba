// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "framesource.h"

#include <QQuickWindow>
#include <QSGImageNode>
#include <QSGRectangleNode>
#include <QSGTransformNode>

#include <memory>

namespace wakaba {

namespace {

QImage copyPixels(const void *pixels, const QSize &size)
{
    const auto *bytes = static_cast<const uchar *>(pixels);
    return QImage(bytes, size.width(), size.height(), qsizetype(size.width()) * 4,
                  QImage::Format_RGB32)
            .copy();
}

} // namespace

// It moves nothing. But where there is no graphics card, Qt only knows the place of
// children added later when their parent is a node of this kind; otherwise they would be
// drawn in the corner of the window.
class CpuFrameSource::Node : public QSGTransformNode
{
public:
    explicit Node(QQuickWindow *window) : m_background(window->createRectangleNode())
    {
        m_background->setColor(Qt::white);
        appendChildNode(m_background);
    }

    void update(QQuickWindow *window, const QRectF &area, Layer &page, Layer &menu)
    {
        m_background->setRect(area);
        updateLayer(m_page, page, window, area);
        updateLayer(m_menu, menu, window, area);
    }

private:
    // Children are owned by this node and drawn in the order they were added,
    // so the menu is always taken out and added again after the page.
    void updateLayer(QSGImageNode *&node, Layer &layer, QQuickWindow *window, const QRectF &area)
    {
        const QRectF visible = layer.area & area;
        if (layer.image.isNull() || visible.isEmpty()) {
            delete std::exchange(node, nullptr);
            return;
        }
        if (!node) {
            node = window->createImageNode();
            node->setOwnsTexture(true);
            node->setFiltering(QSGTexture::Linear);
            layer.changed = true;
        }
        if (std::exchange(layer.changed, false))
            node->setTexture(
                    window->createTextureFromImage(layer.image, QQuickWindow::TextureIsOpaque));
        const qreal scale = layer.image.width() / layer.area.width();
        node->setRect(visible);
        node->setSourceRect(
                QRectF((visible.topLeft() - layer.area.topLeft()) * scale, visible.size() * scale));
        // Only now: where there is no graphics card, Qt looks at the picture of a node
        // as soon as the node is added.
        if (node->parent())
            removeChildNode(node);
        appendChildNode(node);
    }

    QSGRectangleNode *m_background;
    QSGImageNode *m_page = nullptr;
    QSGImageNode *m_menu = nullptr;
};

void CpuFrameSource::setPage(const void *pixels, const QSize &size, qreal scale)
{
    m_page = {copyPixels(pixels, size), QRectF(QPointF(), QSizeF(size) / scale), true};
}

void CpuFrameSource::setMenu(const void *pixels, const QSize &size)
{
    m_menu.image = copyPixels(pixels, size);
    m_menu.changed = true;
}

void CpuFrameSource::setMenuArea(const QRectF &area)
{
    m_menu.area = area;
}

void CpuFrameSource::hideMenu()
{
    m_menu = {};
}

void CpuFrameSource::clear()
{
    m_page = {};
    m_menu = {};
}

QSGNode *CpuFrameSource::updateNode(QSGNode *node, QQuickWindow *window, const QRectF &area)
{
    auto *root = static_cast<Node *>(node);
    if (!root)
        root = new Node(window);
    root->update(window, area, m_page, m_menu);
    return root;
}

} // namespace wakaba
