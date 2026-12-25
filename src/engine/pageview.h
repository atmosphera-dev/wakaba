// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "contexts.h"

#include <QQuickItem>
#include <QUrl>

#include <memory>

namespace wakaba {

// One web page. It is opened as soon as the item has a context that is ready,
// an address and a size.
class PageView : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    // Can't be changed once the page is open.
    Q_PROPERTY(wakaba::BrowsingContext *context READ context WRITE setContext NOTIFY contextChanged)
    // The address asked for; following links doesn't change it.
    Q_PROPERTY(QUrl address READ address WRITE setAddress NOTIFY addressChanged)
    // The page's process ended by itself, and there is nothing to show until
    // reload() is called.
    Q_PROPERTY(bool stopped READ isStopped NOTIFY stoppedChanged)

public:
    explicit PageView(QQuickItem *parent = nullptr);
    ~PageView() override;

    BrowsingContext *context() const;
    void setContext(BrowsingContext *context);

    QUrl address() const;
    void setAddress(const QUrl &address);

    bool isStopped() const;

    Q_INVOKABLE void reload();

    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;

signals:
    void contextChanged();
    void addressChanged();
    void stoppedChanged();

protected:
    void componentComplete() override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void itemChange(ItemChange change, const ItemChangeData &data) override;
    QSGNode *updatePaintNode(QSGNode *node, UpdatePaintNodeData *data) override;

    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    void hoverMoveEvent(QHoverEvent *event) override;
    void hoverLeaveEvent(QHoverEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void inputMethodEvent(QInputMethodEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace wakaba
