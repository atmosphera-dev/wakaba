// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "styleeditor.h"

#include "inlinestyle.h"
#include "protocolclient.h"

#include <QJsonArray>

#include <algorithm>
#include <utility>

namespace wakaba {

using namespace Qt::StringLiterals;

StyleEditor::StyleEditor(ProtocolClient *client, RemoveEmptyStyle removeEmptyStyle, QObject *parent)
    : QObject(parent), m_client(client), m_removeEmptyStyle(std::move(removeEmptyStyle))
{
}

void StyleEditor::setNode(int element, int nodeId, bool hasStyleAttribute)
{
    // Elements that were only looked at need no memory.
    m_elements.removeIf([this, element](const auto &it) {
        return it.key() != element && !it->touched
                && !(m_underWay && m_underWay->element == it.key());
    });

    Element &known = m_elements[element];
    adoptNodeId(known, nodeId);
    known.hasStyleAttribute = hasStyleAttribute;
    report(element);
    sendNext();
}

void StyleEditor::adoptNodeId(Element &element, int nodeId)
{
    if (element.nodeId == nodeId)
        return;
    element.nodeId = nodeId;
    element.reported = false;
    element.current.reset();
}

void StyleEditor::report(int element)
{
    Element &known = m_elements[element];
    const bool isChanged = !known.accepted.isEmpty();
    if (known.nodeId != 0 && std::exchange(known.reported, isChanged) != isChanged)
        emit nodeChanged(known.nodeId, isChanged);
}

void StyleEditor::change(int element, const StyleChange &change)
{
    const auto it = m_elements.find(element);
    if (it == m_elements.end())
        return;
    it->touched = true;
    const auto same = std::ranges::find(it->wanted, change.property, &StyleChange::property);
    if (same == it->wanted.end()) {
        it->wanted.append(change);
    } else {
        same->value = change.value;
        same->inOtherWords = change.inOtherWords;
    }
    wishChanged(element);
}

void StyleEditor::undo(int element, const QString &property)
{
    const auto it = m_elements.find(element);
    if (it == m_elements.end())
        return;
    it->wanted.removeIf([&](const StyleChange &c) { return c.property == property; });
    wishChanged(element);
}

void StyleEditor::wishChanged(int element)
{
    sendNext();
    // Back to what the page already has: there is nothing to wait for.
    if (isSettled(element))
        emit settled(element);
}

bool StyleEditor::isSettled(int element) const
{
    const auto it = m_elements.constFind(element);
    return it == m_elements.cend()
            || (it->wanted == it->accepted && !(m_underWay && m_underWay->element == element));
}

bool StyleEditor::isChanged(int nodeId) const
{
    const auto it = m_elements.constFind(elementOf(nodeId));
    return it != m_elements.cend() && !it->accepted.isEmpty();
}

void StyleEditor::expireNodeIds()
{
    for (Element &element : m_elements)
        adoptNodeId(element, 0);
}

void StyleEditor::renewNodeIds()
{
    QList<int> elements;
    QJsonArray backendIds;
    for (auto it = m_elements.cbegin(); it != m_elements.cend(); ++it) {
        if (it->touched) {
            elements.append(it.key());
            backendIds.append(it.key());
        }
    }
    if (elements.isEmpty())
        return;
    m_client->request(u"DOM.pushNodesByBackendIdsToFrontend"_s, {{u"backendNodeIds"_s, backendIds}},
                      this, [this, elements](const ProtocolReply &reply) {
                          // In the order asked, 0 for a node that is gone.
                          const QJsonArray nodeIds = reply.result.value("nodeIds"_L1).toArray();
                          for (qsizetype i = 0; i < elements.size() && i < nodeIds.size(); ++i) {
                              const auto it = m_elements.find(elements[i]);
                              if (it == m_elements.end() || nodeIds[i].toInt() == 0)
                                  continue;
                              adoptNodeId(*it, nodeIds[i].toInt());
                              report(elements[i]);
                          }
                          sendNext();
                      });
}

void StyleEditor::clear()
{
    m_elements.clear();
    m_underWay.reset();
}

void StyleEditor::onDomEvent(const QString &method, const QJsonObject &params)
{
    const auto invalidate = [this](int nodeId, bool hasStyleAttribute, const QString &newText) {
        const auto it = m_elements.find(elementOf(nodeId));
        if (it == m_elements.end())
            return;
        it->hasStyleAttribute = hasStyleAttribute;
        const bool isOurs = m_underWay && m_underWay->element == it.key() && hasStyleAttribute
                && newText == m_underWay->text;
        if (isOurs)
            return;
        if (m_underWay && m_underWay->element == it.key())
            m_underWay->pageInterfered = true;
        if (!it->current || it->current->text != newText)
            it->current.reset();
    };

    if (method == "DOM.inlineStyleInvalidated"_L1) {
        for (const QJsonValue &nodeId : params.value("nodeIds"_L1).toArray())
            invalidate(nodeId.toInt(), true, {});
    } else if (params.value("name"_L1) == "style"_L1) {
        const int nodeId = params.value("nodeId"_L1).toInt();
        if (method == "DOM.attributeModified"_L1)
            invalidate(nodeId, true, params.value("value"_L1).toString());
        else if (method == "DOM.attributeRemoved"_L1)
            invalidate(nodeId, false, {});
    }
}

std::optional<StyleEditor::InlineText> StyleEditor::readInlineText(const QJsonObject &style)
{
    const QString styleSheetId = style.value("styleSheetId"_L1).toString();
    const QJsonObject range = style.value("range"_L1).toObject();
    if (styleSheetId.isEmpty() || range.isEmpty())
        return std::nullopt;
    return InlineText{style.value("cssText"_L1).toString(), styleSheetId, range};
}

// Always built from the original, so that nothing is left of a change taken back.
QString StyleEditor::textWith(const Element &element, const QList<StyleChange> &changes)
{
    QString text = element.original;
    for (const StyleChange &change : changes)
        text = withStyle(text, change.property, change.value);
    return text;
}

void StyleEditor::sendNext()
{
    if (m_underWay)
        return;
    const auto next = std::ranges::find_if(m_elements, [](const Element &element) {
        return element.nodeId != 0 && element.wanted != element.accepted;
    });
    if (next == m_elements.end())
        return;

    const int element = next.key();
    m_underWay = UnderWay{.element = element};
    if (next->current)
        writeText(element, true);
    else
        readText(element);
}

void StyleEditor::readText(int element)
{
    m_client->request(u"CSS.getInlineStylesForNode"_s, {{u"nodeId"_s, m_elements[element].nodeId}},
                      this,
                      [this, element](const ProtocolReply &reply) { onTextRead(element, reply); });
}

void StyleEditor::onTextRead(int element, const ProtocolReply &reply)
{
    if (reply.outcome == ProtocolReply::Outcome::PageGone) {
        m_underWay.reset();
        return;
    }
    const auto current = readInlineText(reply.result.value("inlineStyle"_L1).toObject());
    if (!current) {
        m_underWay->changes = m_elements[element].wanted;
        refuse(element);
        return;
    }

    Element &known = m_elements[element];
    known.current = current;
    if (known.accepted.isEmpty()) {
        known.original = current->text;
        known.originalHadAttribute = known.hasStyleAttribute;
    } else if (current->text != known.written) {
        // The page changed its own part. Keep that, but not our part, in the original.
        QString original = current->text;
        for (const StyleChange &change : std::as_const(known.accepted))
            original = withStyleFrom(known.original, original, change.property);
        known.original = original;
        known.originalHadAttribute |= !original.isEmpty();
    }
    writeText(element, false);
}

void StyleEditor::writeText(int element, bool usesKnownText)
{
    const Element &known = m_elements[element];
    m_underWay = UnderWay{
            .element = element,
            .text = textWith(known, known.wanted),
            .changes = known.wanted,
            .usesKnownText = usesKnownText,
    };
    const QJsonObject edit{
            {u"styleSheetId"_s, known.current->styleSheetId},
            {u"range"_s, known.current->range},
            {u"text"_s, m_underWay->text},
    };
    m_client->request(u"CSS.setStyleTexts"_s, {{u"edits"_s, QJsonArray{edit}}}, this,
                      [this](const ProtocolReply &reply) { onTextWritten(reply); });
}

void StyleEditor::onTextWritten(const ProtocolReply &reply)
{
    if (reply.outcome == ProtocolReply::Outcome::PageGone) {
        m_underWay.reset();
        return;
    }
    const UnderWay done = *m_underWay;
    Element &element = m_elements[done.element];
    if (!reply.ok()) {
        element.current.reset();
        // The page may have changed the attribute since we read it.
        if (done.usesKnownText)
            readText(done.element);
        else
            refuse(done.element);
        return;
    }

    element.accepted = done.changes;
    element.written = done.text;
    element.current = readInlineText(reply.result["styles"_L1][0].toObject());
    if (done.pageInterfered)
        element.current.reset();

    if (done.text.isEmpty() && !element.originalHadAttribute) {
        // Compare and remove in one operation in the page's private world, and do not
        // report settlement until it answers. The page may have written since our undo.
        element.current.reset();
        m_removeEmptyStyle(element.nodeId, this, [this, id = done.element](bool removed) {
            if (!m_underWay || m_underWay->element != id || !m_elements.contains(id))
                return;
            if (removed)
                m_elements[id].hasStyleAttribute = false;
            finish(id);
        });
        return;
    }
    finish(done.element);
}

// Goes back to what the page has, unless something newer was wished in the meantime.
void StyleEditor::refuse(int element)
{
    Element &known = m_elements[element];
    if (known.wanted == m_underWay->changes)
        known.wanted = known.accepted;
    finish(element);
}

void StyleEditor::finish(int element)
{
    m_underWay.reset();
    report(element);
    if (isSettled(element))
        emit settled(element);
    sendNext();
}

int StyleEditor::elementOf(int nodeId) const
{
    const auto it = std::ranges::find(m_elements, nodeId, &Element::nodeId);
    return it == m_elements.cend() || nodeId == 0 ? 0 : it.key();
}

} // namespace wakaba
