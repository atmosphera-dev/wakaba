// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QImage>
#include <QRectF>

class QQuickWindow;
class QSGNode;

namespace wakaba {

// Turns the pictures of a page into scene graph nodes.
class FrameSource
{
public:
    virtual ~FrameSource() = default;

    // Returns the node showing the page inside area, reusing node when it is
    // not null. Runs on the render thread while the GUI thread waits.
    virtual QSGNode *updateNode(QSGNode *node, QQuickWindow *window, const QRectF &area) = 0;
};

// Pictures in main memory, copied as they arrive.
class CpuFrameSource : public FrameSource
{
public:
    // Pixels are BGRA, four bytes each, without gaps between the lines. Scale is
    // the number of pixels per unit of the item.
    void setPage(const void *pixels, const QSize &size, qreal scale);

    // The open list of a <select>, drawn over the page. The area is in units of
    // the item.
    void setMenu(const void *pixels, const QSize &size);
    void setMenuArea(const QRectF &area);
    void hideMenu();

    void clear();

    QSGNode *updateNode(QSGNode *node, QQuickWindow *window, const QRectF &area) override;

private:
    struct Layer
    {
        QImage image;
        QRectF area;
        bool changed = false;
    };

    class Node;

    Layer m_page;
    Layer m_menu;
};

} // namespace wakaba
