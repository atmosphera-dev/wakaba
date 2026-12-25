// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "pagereport.h"
#include "protocolclient.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointF>
#include <QRectF>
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
    // Its border box in the view, in device independent pixels as QML uses them.
    // Moves at once; nodeId follows a moment later.
    Q_PROPERTY(QRectF box READ box NOTIFY boxChanged)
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
    QRectF box() const { return m_box; }
    QPointF scroll() const { return m_report.scroll; }
    QSizeF viewSize() const { return m_report.viewSize; }
    QSizeF pageSize() const { return m_report.pageSize; }
    double zoom() const { return m_zoom; }

    // Points at a node as if the mouse did, until the mouse moves over the page again.
    // For text this is the element around it.
    Q_INVOKABLE void pointAt(int nodeId);

    // The answers are empty when there is none. Callbacks end with their context.
    void nodeAt(QPointF view, const QObject *context, std::function<void(int nodeId)> callback);
    void boxOf(int nodeId, const QObject *context, std::function<void(QRectF view)> callback);
    void computedStyles(int nodeId, const QObject *context,
                        std::function<void(const std::optional<Styles> &)> callback);
    // Which of these properties are "auto". Computed styles only tell the resulting size.
    void automaticProperties(int nodeId, const QStringList &properties, const QObject *context,
                             std::function<void(const std::optional<QStringList> &)> callback);

    // Styles can be read and changed only from then on.
    bool stylesReady() const { return m_stylesReady; }

    ProtocolClient *client() { return &m_client; }

signals:
    // The result of DOM.getDocument. All node ids are new.
    void documentRead(const QJsonObject &document);
    // Every DOM event, unchanged. Children missing in an event arrive as DOM.setChildNodes.
    void domEvent(const QString &method, const QJsonObject &params);
    // The same page, but its node ids are void. documentRead() follows.
    void idsExpired();
    // The page is gone. The next one reports itself with documentRead().
    void pageLeft();

    void nodeIdChanged();
    void boxChanged();
    void viewChanged();
    void stylesReadyChanged();
    // A part of the protocol is missing in this engine.
    void setupFailed(const QString &method);

private:
    using ObjectCallback = std::function<void(const QString &objectId)>;

    void setUp(const QString &method, const QJsonObject &params = {},
               std::function<void()> done = {});
    void onEvent(const QString &method, const QJsonObject &params);
    void onReport(const PageReport &report);
    void leavePage();
    void expireIds();
    void readDocument();
    void readDocumentInSteps();
    void readZoom();
    void requestChildren(int nodeId);
    void identifyPointedElement();
    void setNodeId(int nodeId);
    void updateBox();
    void privateObject(int nodeId, const QObject *context, ObjectCallback callback);
    void release(const QString &objectId);

    ProtocolClient m_client;
    PageReport m_report;
    double m_zoom = 1;
    int m_nodeId = 0;
    QRectF m_box;
    // The private world of the current page, 0 until it reported.
    int m_world = 0;
    bool m_documentRead = false;
    bool m_stylesReady = false;
};

} // namespace wakaba
