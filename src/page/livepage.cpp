// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "livepage.h"

#include "csscolor.h"

#include <utility>

namespace wakaba {

LivePage::LivePage(ProtocolTransport *transport, QObject *parent)
    : QObject(parent), m_inspector(transport), m_source(&m_tree), m_styles(&m_inspector)
{
    connectTree();
    connectPointing();
}

void LivePage::start()
{
    m_inspector.start();
}

// Keeps the tree, and with it the source, as the page is.
void LivePage::connectTree()
{
    connect(&m_inspector, &PageInspector::documentRead, &m_tree, &DomTree::setDocument);
    connect(&m_inspector, &PageInspector::domEvent, &m_tree, &DomTree::handleEvent);
    connect(&m_inspector, &PageInspector::attributesRead, &m_tree, &DomTree::setAttributes);
    connect(&m_inspector, &PageInspector::pageLeft, this, &LivePage::leavePage);

    connect(&m_tree, &DomTree::documentNeeded, &m_inspector, &PageInspector::requestDocument);
    connect(&m_tree, &DomTree::childrenNeeded, &m_inspector, &PageInspector::requestChildren);
    connect(&m_tree, &DomTree::inlineStylesInvalidated, &m_inspector,
            &PageInspector::requestAttributes);

    connect(&m_styles, &StyleModel::elementChanged, &m_source, &SourceModel::setChanged);
    connect(&m_source, &SourceModel::contentsShown, &m_inspector, &PageInspector::setEntered);
}

void LivePage::connectPointing()
{
    // Also when the page names the same node again: here, another one may have been pointed
    // at in the source since.
    connect(&m_inspector, &PageInspector::nodeIdentified, this, &LivePage::onNodeIdentified);
    connect(&m_inspector, &PageInspector::boxChanged, this, &LivePage::pointedBoxChanged);
    connect(&m_inspector, &PageInspector::viewChanged, this, &LivePage::onViewChanged);
    connect(&m_inspector, &PageInspector::backgroundChanged, this, &LivePage::updateDark);
}

void LivePage::leavePage()
{
    m_placeNode = 0;
    m_showWhenFound = false;
    m_unconfirmed.clear();
    setPointed(0);
    m_tree.setDocument({});
}

void LivePage::touchPage()
{
    m_lead = Side::Page;
}

void LivePage::touchSource()
{
    m_lead = Side::Source;
}

void LivePage::pointFromSource(int nodeId)
{
    touchSource();
    const DomNode *node = m_tree.node(nodeId);
    if (!node)
        return;
    // The line lights up at once; the outline on the page needs a moment. What is
    // not an element is marked by the element around it, which the page finds.
    if (node->type == DomNode::Element) {
        m_unconfirmed.append(nodeId);
        setPointed(nodeId);
    }
    m_inspector.pointAt(nodeId);
}

void LivePage::showOnPage(int nodeId)
{
    pointFromSource(nodeId);
    m_inspector.scrollTo(nodeId);
}

void LivePage::notePlace(QPointF view)
{
    m_place = view;
    m_showWhenFound = false;
    findPlace();
}

void LivePage::findPlace()
{
    m_placeNode = 0;
    m_inspector.elementAt(m_place, this, [this, asked = ++m_placesAsked](int nodeId) {
        if (asked != m_placesAsked)
            return;
        m_placeNode = nodeId;
        if (std::exchange(m_showWhenFound, false))
            showInSource(nodeId);
    });
}

void LivePage::showPlaceInSource()
{
    if (m_tree.node(m_placeNode)) {
        showInSource(m_placeNode);
        return;
    }
    // Not known yet, or the page has replaced it.
    m_showWhenFound = true;
    if (m_placeNode != 0)
        findPlace();
}

void LivePage::showInSource(int nodeId)
{
    if (!m_tree.node(nodeId))
        return;
    m_source.openAround(nodeId);
    pointFromSource(nodeId);
    emit showWanted();
}

void LivePage::onNodeIdentified()
{
    const int nodeId = m_inspector.nodeId();
    if (const auto asked = m_unconfirmed.indexOf(nodeId); asked >= 0) {
        // Answers come in the order of the questions. A newer one is on its way.
        m_unconfirmed.remove(0, asked + 1);
        if (!m_unconfirmed.isEmpty())
            return;
    } else {
        m_unconfirmed.clear();
    }
    setPointed(nodeId);
    if (nodeId != 0 && m_inspector.isPointedByMouse())
        emit revealWanted();
}

void LivePage::setPointed(int nodeId)
{
    if (std::exchange(m_pointed, nodeId) != nodeId)
        emit pointedNodeChanged();
}

void LivePage::updateDark()
{
    const auto background = parseComputedColor(m_inspector.background());
    const bool dark = background && wakaba::isDark(*background);
    if (std::exchange(m_dark, dark) != dark)
        emit darkChanged();
}

void LivePage::onViewChanged()
{
    const QPointF scroll = m_inspector.scroll();
    if (std::exchange(m_scroll, scroll) != scroll && m_lead == Side::Page)
        follow();
}

// One question at a time; while it is under way only the newest place counts.
void LivePage::follow()
{
    if (m_followUnderWay) {
        m_followAgain = true;
        return;
    }
    m_followUnderWay = true;
    m_followAgain = false;
    m_inspector.middleOfView(this, [this](int nodeId, double part) {
        m_followUnderWay = false;
        if (m_lead != Side::Page)
            return;
        if (nodeId != 0)
            emit followWanted(nodeId, part);
        if (m_followAgain)
            follow();
    });
}

} // namespace wakaba
