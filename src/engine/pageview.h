// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "contexts.h"
#include "filerequest.h"
#include "pagedialogs.h"
#include "pagetarget.h"

#include <QQuickItem>
#include <QUrl>

#include <memory>

namespace wakaba {

class ProtocolTransport;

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
    // While this is on, the page doesn't notice the mouse moving over it. Afterwards it
    // learns at once where the mouse is.
    Q_PROPERTY(bool mouseHeld READ isMouseHeld WRITE setMouseHeld NOTIFY mouseHeldChanged)
    // The page that is shown. Its address and title are empty while there is none.
    Q_PROPERTY(QString shownAddress READ shownAddress NOTIFY shownAddressChanged)
    Q_PROPERTY(QString title READ title NOTIFY titleChanged)
    Q_PROPERTY(bool loading READ isLoading NOTIFY loadingChanged)
    Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY loadingChanged)
    Q_PROPERTY(bool canGoForward READ canGoForward NOTIFY loadingChanged)
    // What the page wants from the user, and what the user can do with it.
    Q_PROPERTY(wakaba::PageDialogs *dialogs READ dialogs CONSTANT)
    Q_PROPERTY(wakaba::PageTarget *target READ target CONSTANT)
    Q_PROPERTY(wakaba::FileRequest *files READ files CONSTANT)

public:
    explicit PageView(QQuickItem *parent = nullptr);
    ~PageView() override;

    BrowsingContext *context() const;
    void setContext(BrowsingContext *context);

    QUrl address() const;
    void setAddress(const QUrl &address);

    bool isStopped() const;

    bool isMouseHeld() const;
    void setMouseHeld(bool held);

    QString shownAddress() const;
    QString title() const;
    bool isLoading() const;
    bool canGoBack() const;
    bool canGoForward() const;

    PageDialogs *dialogs() const;
    PageTarget *target() const;
    FileRequest *files() const;

    // Page zoom, 1 for 100%. Belongs to the open page.
    void setZoom(double zoom);

    Q_INVOKABLE void reload();
    Q_INVOKABLE void goBack();
    Q_INVOKABLE void goForward();
    // Closes the page, which may ask the user first. True when it is still open: then
    // closed() follows, unless the user stays; see PageDialogs::stayed().
    Q_INVOKABLE bool requestClose();

    // The user chose something else than what is under the mouse. The page hears of the mouse
    // again when that moves, and not of where it already was; see mouseHeld.
    void forgetMovement();

    // DevTools messages to and from the page; works between opened() and closed().
    // It may be kept longer than the item, and then leads nowhere.
    std::shared_ptr<ProtocolTransport> transport() const;

    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;

signals:
    void contextChanged();
    void addressChanged();
    void stoppedChanged();
    void mouseHeldChanged();
    void shownAddressChanged();
    void titleChanged();
    void loadingChanged();
    void opened();
    void closed();
    // The user moved the mouse over the page, clicked, scrolled or pressed a key in it.
    void touched();
    // The mouse is about to move over the page. Sent before the page knows.
    void mouseMoving(QPointF scenePosition);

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
    void hoverEnterEvent(QHoverEvent *event) override;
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
