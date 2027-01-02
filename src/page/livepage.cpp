// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "livepage.h"

#include "csscolor.h"
#include "firstheading.h"

#include <chrono>
#include <utility>

namespace wakaba {

using namespace Qt::StringLiterals;

// Pages can change at every frame. Nobody reads that fast.
constexpr std::chrono::milliseconds GlimpseInterval{200};

LivePage::LivePage(ProtocolTransport *transport, QObject *parent)
    : QObject(parent),
      m_inspector(transport),
      m_source(&m_tree),
      m_steps([this](int element) { return m_tree.nodeOf(element) != 0; }),
      m_values(&m_inspector, &m_tree, &m_steps),
      m_styles(&m_inspector, &m_steps)
{
    connectTree();
    connectEdits();
    connectPointing();
}

void LivePage::start()
{
    m_inspector.start();
}

// Keeps the tree, and with it the source, as the page is.
void LivePage::connectTree()
{
    connect(&m_inspector, &PageInspector::documentRead, this, &LivePage::readDocument);
    connect(&m_inspector, &PageInspector::domEvent, &m_tree, &DomTree::handleEvent);
    connect(&m_inspector, &PageInspector::domEvent, this, &LivePage::contentChanged);
    connect(&m_inspector, &PageInspector::attributesRead, &m_tree, &DomTree::setAttributes);
    connect(&m_inspector, &PageInspector::pageLeft, this, &LivePage::leavePage);

    connect(&m_tree, &DomTree::documentNeeded, &m_inspector, &PageInspector::requestDocument);
    connect(&m_tree, &DomTree::childrenNeeded, &m_inspector, &PageInspector::requestChildren);
    connect(&m_tree, &DomTree::inlineStylesInvalidated, &m_inspector,
            &PageInspector::requestAttributes);

    m_nextGlimpse.setSingleShot(true);
    m_nextGlimpse.setInterval(GlimpseInterval);
    connect(&m_nextGlimpse, &QTimer::timeout, this, &LivePage::updateGlimpse);
    connect(&m_tree, &DomTree::documentReset, this, &LivePage::updateGlimpse);
    const auto updateSoon = [this] {
        if (!m_nextGlimpse.isActive())
            m_nextGlimpse.start();
    };
    connect(&m_tree, &DomTree::childChanged, this, updateSoon);
    connect(&m_tree, &DomTree::childrenReplaced, this, updateSoon);

    connect(&m_source, &SourceModel::contentsShown, &m_inspector, &PageInspector::setEntered);
}

void LivePage::connectEdits()
{
    connect(&m_styles, &StyleModel::elementChanged, this, &LivePage::updateChanged);
    connect(&m_values, &ValueEditor::elementChanged, this, &LivePage::updateChanged);
    connect(&m_source, &SourceModel::edited, &m_values, &ValueEditor::change);
    connect(&m_source, &SourceModel::editEnded, this, [this] {
        m_steps.endStep();
        if (m_values.isSettled())
            m_source.forgetDraft();
    });
    connect(&m_source, &SourceModel::putBackWanted, &m_values, &ValueEditor::putBack);
    connect(&m_values, &ValueEditor::remarked, &m_source, &SourceModel::setRemark);
    connect(&m_values, &ValueEditor::settled, &m_source, &SourceModel::forgetDraft);
    connect(&m_source, &SourceModel::undoWanted, this, [this] {
        m_styles.endEdit();
        m_steps.undo();
    });
    connect(&m_steps, &EditSteps::canUndoChanged, &m_source,
            [this] { m_source.setCanUndo(m_steps.canUndo()); });
    connect(&m_inspector, &PageInspector::pageLeft, &m_steps, &EditSteps::clear);
    connect(&m_tree, &DomTree::nodesRemoved, &m_steps, &EditSteps::lookAgain);
    connect(&m_tree, &DomTree::documentReset, &m_steps, &EditSteps::lookAgain);
}

void LivePage::updateChanged(int elementId)
{
    m_source.setChanged(elementId, m_styles.isChanged(elementId) || m_values.isChanged(elementId));
}

void LivePage::connectPointing()
{
    // Also when the page names the same node again: here, another one may have been pointed
    // at in the source since.
    connect(&m_inspector, &PageInspector::nodeIdentified, this, &LivePage::onNodeIdentified);
    connect(&m_inspector, &PageInspector::boxChanged, this, &LivePage::pointedBoxChanged);
    connect(&m_inspector, &PageInspector::seenChanged, this, &LivePage::updatePointedHidden);
    connect(&m_inspector, &PageInspector::viewChanged, this, &LivePage::onViewChanged);
    connect(&m_inspector, &PageInspector::backgroundChanged, this, &LivePage::updateDark);
    connect(&m_styles, &StyleModel::chosen, this, &LivePage::choose);
}

void LivePage::setEngineMessageShown(bool shown)
{
    if (std::exchange(m_engineMessageShown, shown) != shown && shown)
        m_inspector.requestDocument();
}

void LivePage::readDocument(const QJsonObject &document)
{
    const QString address = document["root"_L1]["documentURL"_L1].toString();
    if (m_engineMessageShown || !address.startsWith("chrome-error:"_L1))
        m_tree.setDocument(document);
}

void LivePage::leavePage()
{
    m_placeNode = 0;
    m_showWhenFound = false;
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
    choose(nodeId);
}

void LivePage::choose(int nodeId)
{
    const DomNode *node = m_tree.node(nodeId);
    if (!node)
        return;
    // The line lights up at once; the outline on the page needs a moment. What is
    // not an element is marked by the element around it, which the page finds.
    if (node->type == DomNode::Element)
        setPointed(nodeId);
    m_inspector.pointAt(nodeId);
    emit chosen();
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
    setPointed(nodeId);
    if (nodeId != 0 && m_inspector.isPointedByMouse())
        emit revealWanted();
}

void LivePage::setPointed(int nodeId)
{
    if (std::exchange(m_pointed, nodeId) != nodeId)
        emit pointedNodeChanged();
    updatePointedHidden();
}

// Right after a choice in the source, the page still tells about the element before it.
void LivePage::updatePointedHidden()
{
    const bool hidden =
            m_pointed != 0 && m_pointed == m_inspector.nodeId() && !m_inspector.isSeen();
    if (std::exchange(m_pointedHidden, hidden) != hidden)
        emit pointedHiddenChanged();
}

void LivePage::updateDark()
{
    const auto background = parseComputedColor(m_inspector.background());
    const bool dark = background && wakaba::isDark(*background);
    if (std::exchange(m_dark, dark) != dark)
        emit darkChanged();
}

void LivePage::updateGlimpse()
{
    const QString glimpse = firstHeading(m_tree);
    if (std::exchange(m_glimpse, glimpse) != glimpse)
        emit glimpseChanged();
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
