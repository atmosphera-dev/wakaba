// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "pagereport.h"
#include "protocolclient.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QSet>
#include <QSizeF>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

namespace wakaba {

class ProtocolTransport;

// Follows the page in one view: its nodes, the pointed element, and how it is scrolled.
//
// Node ids are DevTools node ids. They are valid until idsExpired() or pageLeft().
class PageInspector : public QObject
{
    Q_OBJECT
    // The pointed element, or 0. It stays when the mouse leaves the page.
    Q_PROPERTY(int nodeId READ nodeId NOTIFY nodeIdChanged)
    // The part of its border box that can be seen in the view, in device independent pixels
    // as QML uses them. Empty when none of it can be seen.
    // Moves at once; nodeId follows a moment later.
    Q_PROPERTY(QRectF box READ box NOTIFY boxChanged)
    // Whether the element can be seen on the page right now. Known when nodeId is.
    Q_PROPERTY(bool seen READ isSeen NOTIFY seenChanged)
    // In CSS pixels.
    Q_PROPERTY(QPointF scroll READ scroll NOTIFY viewChanged)
    Q_PROPERTY(QSizeF viewSize READ viewSize NOTIFY viewChanged)
    Q_PROPERTY(QSizeF pageSize READ pageSize NOTIFY viewChanged)
    // CSS pixels to device independent pixels.
    Q_PROPERTY(double zoom READ zoom NOTIFY viewChanged)

public:
    using Styles = QHash<QString, QString>;

    // The transport must outlive the inspector.
    explicit PageInspector(ProtocolTransport *transport, QObject *parent = nullptr);

    // Call once, when the view can take messages. Works before and after a page is loaded.
    void start();

    int nodeId() const { return m_nodeId; }
    // An identification can still be in flight after the page reports a newer element.
    bool isCurrentNode(int nodeId) const
    {
        return nodeId == m_nodeId && m_identified == m_report.element;
    }
    QRectF box() const { return m_box; }
    bool isSeen() const { return m_report.seen; }
    QPointF scroll() const { return m_report.scroll; }
    QSizeF viewSize() const { return m_report.viewSize; }
    QSizeF pageSize() const { return m_report.pageSize; }
    double zoom() const { return m_zoom; }
    // Whether the pointed element was found by moving the mouse over the page, and not
    // because the page moved or because of pointAt().
    bool isPointedByMouse() const { return m_report.byMouse; }
    // The color the page is painted on, as a computed color. Empty before the first report.
    QString background() const { return m_report.background; }

    // Points at a node, because it was chosen right now, until the mouse moves over the page
    // again. What the mouse did before doesn't count any more, however late the page tells
    // about it. For text this is the element around it.
    Q_INVOKABLE void pointAt(int nodeId);

    // The mouse is only passing by. The pointed element stays, also when the mouse was about
    // to stay on another one.
    void passBy();
    // Hidden tabs cannot select an element through a delayed mouse report.
    void setMouseEnabled(bool enabled);

    // Scrolls the page until the node can be seen.
    void scrollTo(int nodeId);

    // Whether the mouse finds the elements inside this <svg> or <iframe>. At first it finds
    // only the whole of it.
    void setEntered(int nodeId, bool entered);

    // The element nearest to the middle of the view, and how much of it, from 0 to 1, is
    // above the middle. 0 when there is none.
    void middleOfView(const QObject *context,
                      std::function<void(int nodeId, double partAbove)> callback);

    // The element the mouse would find at this place in the view, 0 when there is none. For
    // the place where a menu was asked for it is the one that was there at that moment.
    void elementAt(QPointF view, const QObject *context, std::function<void(int nodeId)> callback);

    // The answers are empty when there is none. Callbacks end with their context.
    void nodeAt(QPointF view, const QObject *context, std::function<void(int nodeId)> callback);
    void boxOf(int nodeId, const QObject *context, std::function<void(QRectF view)> callback);
    void computedStyles(int nodeId, const QObject *context,
                        std::function<void(const std::optional<Styles> &)> callback);
    // Which of these properties are "auto". Computed styles only tell the resulting size.
    void automaticProperties(int nodeId, const QStringList &properties, const QObject *context,
                              std::function<void(const std::optional<QStringList> &)> callback);
    // The page takes these at once, and answers whether it did. Tells about them like about
    // any other change of the tree.
    void setText(int nodeId, const QString &text, const QObject *context,
                 std::function<void(bool ok)> callback);
    void setAttribute(int nodeId, const QString &name, const QString &value, const QObject *context,
                      std::function<void(bool ok)> callback);
    // Whether the browser knows a style property, and whether this can be its value. A page that
    // can't tell takes any.
    void checkStyle(int nodeId, const QString &property, const QString &value,
                    const QObject *context, std::function<void(bool isKnown, bool fits)> callback);
    // Whether this makes sense as an address in the page, where a part of one can be enough.
    // A page that can't tell takes any.
    void isAddress(int nodeId, const QString &text, const QObject *context,
                   std::function<void(bool)> callback);
    // Conditional cleanup is one synchronous operation in the isolated DOM world.
    void removeEmptyStyle(int nodeId, const QObject *context, std::function<void(bool)> callback);

    // For a tree of the page that notices a gap. Asking twice for the same thing while the
    // first answer is on its way does nothing.

    // Reads the document again; all node ids become void. A new page is read without asking.
    Q_INVOKABLE void requestDocument();
    // They arrive as DOM.setChildNodes, a few levels at a time.
    Q_INVOKABLE void requestChildren(int nodeId);
    // Each answer comes with attributesRead().
    Q_INVOKABLE void requestAttributes(const QList<int> &nodeIds);

    // Styles can be read and changed only from then on.
    bool stylesReady() const { return m_stylesReady; }

    ProtocolClient *client() { return &m_client; }

signals:
    // The result of DOM.getDocument. All node ids are new.
    void documentRead(const QJsonObject &document);
    // Every DOM event, unchanged. Children missing in an event arrive as DOM.setChildNodes.
    void domEvent(const QString &method, const QJsonObject &params);
    // The result of DOM.getAttributes.
    void attributesRead(int nodeId, const QJsonObject &attributes);
    // The same page, but its node ids are void. documentRead() follows.
    void idsExpired();
    // The page is gone. The next one reports itself with documentRead().
    void pageLeft();

    void nodeIdChanged();
    // The page said which node is pointed at, whether that is another one or not.
    void nodeIdentified();
    void boxChanged();
    void seenChanged();
    void viewChanged();
    void backgroundChanged();
    void stylesReadyChanged();
    // A part of the protocol is missing in this engine.
    void setupFailed(const QString &method);

private:
    // Without an object the outcome tells why: Refused when the page has no such node any more.
    using ObjectCallback =
            std::function<void(const QString &objectId, ProtocolReply::Outcome outcome)>;

    struct Call
    {
        int nodeId = 0;
        QString function;
        QJsonArray arguments;
        std::function<void()> nodeGone;
    };

    void setUp(const QString &method, const QJsonObject &params = {},
               std::function<void()> done = {});
    void onEvent(const QString &method, const QJsonObject &params);
    void onReport(const PageReport &report);
    bool acceptsMouse(const PageReport &report) const;
    void leavePage();
    void expireIds();
    void readDocument();
    void readDocumentInSteps();
    void readZoom();
    void readClock();
    std::optional<double> pageTime() const;
    void readAttributes(int nodeId);
    void identifyPointedElement();
    void setNodeId(int nodeId);
    void updateBox();
    void tellChoice(int nodeId);
    void giveUpChoice();
    void callInPage(int nodeId, const QString &function, const QJsonArray &arguments = {},
                    const std::function<void()> &nodeGone = {});
    void privateObject(int nodeId, const QObject *context, ObjectCallback callback);
    void release(const QString &objectId);

    ProtocolClient m_client;
    PageReport m_report;
    double m_zoom = 1;
    int m_nodeId = 0;
    // The element of the report that m_nodeId belongs to.
    int m_identified = 0;
    QRectF m_box;
    // When the page's clock was at zero, in milliseconds of our own.
    std::optional<double> m_clockStart;
    // When something was chosen last, on the page's clock. Reports of what was pointed at
    // before are out of date.
    std::optional<double> m_chosenAt;
    // Whether the last report is still about the old element, because the page hasn't
    // answered to the choice yet.
    bool m_choiceUnderWay = false;
    // What the page said last, even if it was out of date.
    PageReport m_lastReport;
    // The private world of the current page, 0 until it reported.
    int m_world = 0;
    // What the page was asked before that, in order.
    QList<Call> m_waitingCalls;
    bool m_documentRead = false;
    bool m_documentUnderWay = false;
    QSet<int> m_childrenUnderWay;
    // Whether to ask again when the answer arrives, because it may be out of date.
    QHash<int, bool> m_attributesUnderWay;
    bool m_stylesReady = false;
    bool m_mouseEnabled = true;
    std::optional<double> m_mouseSince;
};

} // namespace wakaba
