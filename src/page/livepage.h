// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "domtree.h"
#include "editsteps.h"
#include "pageinspector.h"
#include "sourcemodel.h"
#include "stylemodel.h"
#include "valueeditor.h"

#include <QAbstractItemModel>
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QTimer>

namespace wakaba {

class ProtocolTransport;

// Everything the book shows about one page view: the source, the element that is
// pointed at with its styles, and how the two sides follow each other.
//
// The side the user touched last leads. The source follows the page when the
// page is scrolled or pointed at; the page follows the source only on a click.
class LivePage : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QAbstractItemModel *sourceModel READ sourceModel CONSTANT)
    Q_PROPERTY(QAbstractItemModel *stylesModel READ stylesModel CONSTANT)
    // The element that is pointed at on either side, or 0.
    Q_PROPERTY(int pointedNode READ pointedNode NOTIFY pointedNodeChanged)
    // The part of its box that can be seen in the page view. Empty when none can.
    Q_PROPERTY(QRectF pointedBox READ pointedBox NOTIFY pointedBoxChanged)
    // Whether the page has said that the element can't be seen right now.
    Q_PROPERTY(bool pointedHidden READ isPointedHidden NOTIFY pointedHiddenChanged)
    // Whether the page is painted on something dark.
    Q_PROPERTY(bool dark READ isDark NOTIFY darkChanged)
    // A bit of the source to look at while the rest is folded away; see firstHeading().
    Q_PROPERTY(QString glimpse READ glimpse NOTIFY glimpseChanged)

public:
    // The transport must outlive this object.
    explicit LivePage(ProtocolTransport *transport, QObject *parent = nullptr);

    // Call once, when the transport works.
    void start();

    // The engine has a page of its own for what it can't load. Its source is only shown
    // while this is on.
    void setEngineMessageShown(bool shown);
    void setMouseEnabled(bool enabled) { m_inspector.setMouseEnabled(enabled); }

    QAbstractItemModel *sourceModel() { return &m_source; }
    QAbstractItemModel *stylesModel() { return &m_styles; }
    int pointedNode() const { return m_pointed; }
    QRectF pointedBox() const { return m_inspector.box(); }
    bool isPointedHidden() const { return m_pointedHidden; }
    bool isDark() const { return m_dark; }
    QString glimpse() const { return m_glimpse; }
    // How far the page is scrolled, in CSS pixels.
    QPointF pageScroll() const { return m_inspector.scroll(); }

    // Every change of the page's texts, attributes and styles, one after the other.
    EditSteps *steps() { return &m_steps; }
    ValueEditor *values() { return &m_values; }

    // The user moved the mouse, clicked, scrolled or typed on one side.
    Q_INVOKABLE void touchPage();
    Q_INVOKABLE void touchSource();
    // The mouse or the keyboard is on a line of this element in the source. This and all
    // that follows are choices: they count from this moment on, and nothing the mouse did
    // on the page before can take them back.
    Q_INVOKABLE void pointFromSource(int nodeId);
    // The mouse is only passing by on its way somewhere else.
    Q_INVOKABLE void passBy() { m_inspector.passBy(); }
    // The user wants to see this element of the source on the page.
    Q_INVOKABLE void showOnPage(int nodeId);

    // Remembers what is at this place in the page view. The page may move or change until
    // showPlaceInSource().
    Q_INVOKABLE void notePlace(QPointF view);
    // The user wants to see the source of what was there.
    Q_INVOKABLE void showPlaceInSource();

signals:
    void pointedNodeChanged();
    void pointedBoxChanged();
    void pointedHiddenChanged();
    void darkChanged();
    void glimpseChanged();
    // Something in the page is different from before.
    void contentChanged();
    // The user chose an element outside of the page.
    void chosen();
    // The source should show where the pointed element starts.
    void revealWanted();
    // The source should show the pointed element and keep to it.
    void showWanted();
    // The source should have this element in its middle. part is how much of the
    // element, from 0 to 1, is above the middle.
    void followWanted(int nodeId, double part);

private:
    enum class Side { Page, Source };

    void connectTree();
    void connectPointing();
    void connectEdits();
    void updateChanged(int elementId);
    void readDocument(const QJsonObject &document);
    void leavePage();
    void onNodeIdentified();
    void onViewChanged();
    void setPointed(int nodeId);
    void choose(int nodeId);
    void updatePointedHidden();
    void updateDark();
    void updateGlimpse();
    void follow();
    void findPlace();
    void showInSource(int nodeId);

    PageInspector m_inspector;
    DomTree m_tree;
    // Before what marks its lines.
    SourceModel m_source;
    EditSteps m_steps;
    ValueEditor m_values;
    StyleModel m_styles;

    Side m_lead = Side::Page;
    int m_pointed = 0;
    bool m_pointedHidden = false;
    QPointF m_scroll;
    bool m_engineMessageShown = false;
    bool m_dark = false;
    QString m_glimpse;
    QTimer m_nextGlimpse;
    // The place noted last, and what is there, 0 until the page has said it.
    QPointF m_place;
    int m_placeNode = 0;
    int m_placesAsked = 0;
    bool m_showWhenFound = false;
    bool m_followUnderWay = false;
    bool m_followAgain = false;
};

} // namespace wakaba
