// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "contexts.h"
#include "downloadlist.h"
#include "filerequest.h"
#include "otherplaces.h"
#include "pagedialogs.h"
#include "pagetarget.h"
#include "popuprequest.h"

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
    // Whether there is no page and none on its way, as in a new tab.
    Q_PROPERTY(bool empty READ isEmpty NOTIFY emptyChanged)
    // Whether it is the page that a new tab begins with, or that one is on its way. It has no
    // address to show.
    Q_PROPERTY(bool startPage READ isStartPage NOTIFY startPageChanged)
    // Where the page can offer downloads while the user is on it. Without it they are
    // refused.
    Q_PROPERTY(wakaba::DownloadList *downloads READ downloads WRITE setDownloads NOTIFY
                       downloadsChanged)
    // The page's process ended by itself, and there is nothing to show until reload()
    // is called. Only when Wakaba's own page about that can't be shown either.
    Q_PROPERTY(bool stopped READ isStopped NOTIFY stoppedChanged)
    // Whether the page goes on when the item isn't visible, because something else shows
    // what happens in it. Otherwise it rests then.
    Q_PROPERTY(bool awake READ isAwake WRITE setAwake NOTIFY awakeChanged)
    // While this is on, the page doesn't notice the mouse moving over it. Afterwards it
    // learns at once where the mouse is.
    Q_PROPERTY(bool mouseHeld READ isMouseHeld WRITE setMouseHeld NOTIFY mouseHeldChanged)
    // The page that is shown. Its address and title are empty while there is none.
    Q_PROPERTY(QString shownAddress READ shownAddress NOTIFY shownAddressChanged)
    // The address asked for while its page is not there yet, and empty otherwise.
    Q_PROPERTY(QString pendingAddress READ pendingAddress NOTIFY pendingAddressChanged)
    // Whether that is one of Wakaba's own pages, shown at the address of the site that
    // couldn't be. The page "not an address" has none, so shownAddress is empty then.
    Q_PROPERTY(bool ownPage READ isOwnPage NOTIFY ownPageChanged)
    // Whether it is the engine's message about a problem that Wakaba has no page for. All
    // others are only there until Wakaba's page arrives, and not worth seeing.
    Q_PROPERTY(bool engineMessage READ isEngineMessage NOTIFY ownPageChanged)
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

    DownloadList *downloads() const;
    void setDownloads(DownloadList *downloads);

    bool isEmpty() const;
    bool isStartPage() const;
    bool isStopped() const;

    bool isAwake() const;
    void setAwake(bool awake);

    bool isMouseHeld() const;
    void setMouseHeld(bool held);

    QString shownAddress() const;
    QString pendingAddress() const;
    bool isOwnPage() const;
    bool isEngineMessage() const;
    QString title() const;
    bool isLoading() const;
    bool canGoBack() const;
    bool canGoForward() const;

    PageDialogs *dialogs() const;
    PageTarget *target() const;
    FileRequest *files() const;

    // Page zoom, 1 for 100%. Belongs to the open page.
    void setZoom(double zoom);

    // Goes to this address, also when it is the one that was asked for last. When no
    // connection to it is possible, it goes to the other one.
    Q_INVOKABLE void open(const QUrl &address, const QUrl &otherwise = {});
    // Takes the page that another one wants to open; see popupAsked(). It keeps its link to
    // that page. Only for a view that never had a page, in the same context.
    void adopt(const PopupRequest &request);
    // Goes to the page that a new tab begins with, where there is one; see BrowsingContext.
    Q_INVOKABLE void openStartPage();
    // Shows that what was typed is not an address.
    Q_INVOKABLE void showNotAnAddress();
    Q_INVOKABLE void reload();
    // Stops loading. What is there already stays.
    Q_INVOKABLE void stop();
    Q_INVOKABLE void goBack();
    Q_INVOKABLE void goForward();
    // Closes the page, which may ask the user first. True when it is still open: then
    // closed() follows, unless the user stays; see PageDialogs::stayed().
    Q_INVOKABLE bool requestClose();
    // Asks the page like requestClose(), but closes nothing. mayClose() follows, unless the
    // user stays. Whoever keeps the page open then has to call stay().
    Q_INVOKABLE void askToClose(const QString &question = {});
    Q_INVOKABLE void stay();
    // Whether the kid has gone somewhere else in this page since it last had nothing against
    // closing. What was on its way already, or comes by itself, doesn't count.
    bool hasGoneOn() const;
    // Irreversibly release this owner's page and all exposed page state.
    Q_INVOKABLE void retire();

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
    void emptyChanged();
    void startPageChanged();
    void downloadsChanged();
    void stoppedChanged();
    void awakeChanged();
    void mouseHeldChanged();
    void shownAddressChanged();
    void pendingAddressChanged();
    void ownPageChanged();
    void titleChanged();
    void loadingChanged();
    void opened();
    // requested is false when the engine retires a page without a close request.
    void closed(bool requested = true);
    // Another page took the place of the last one.
    void arrived();
    // Wakaba's page about a site that may not be shown is about to come. To be filled in at once.
    void placesAsked(wakaba::OtherPlaces *places);
    // The kid wants to open that site in one of them.
    void placeChosen(int kind, const QString &name, const QUrl &address);
    // The page wants to open another one. It isn't opened unless a view adopts it at once.
    void popupAsked(wakaba::PopupRequest *request);
    void mayClose(const QString &question);
    // Repeatedly interrupted native questions are not approval.
    void closeRefused(const QString &question);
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
