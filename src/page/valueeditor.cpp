// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "valueeditor.h"

#include "domtree.h"
#include "editsteps.h"
#include "pageinspector.h"
#include "sourcetidy.h"

#include <algorithm>
#include <utility>

namespace wakaba {

using namespace Qt::StringLiterals;

// Nothing is a value too. For the steps, a null text means something else.
static QString given(const QString &value)
{
    return value.isNull() ? u""_s : value;
}

ValueEditor::ValueEditor(PageInspector *inspector, const DomTree *tree, EditSteps *steps,
                         QObject *parent)
    : QObject(parent), m_inspector(inspector), m_tree(tree), m_steps(steps)
{
    connect(inspector, &PageInspector::pageLeft, this, &ValueEditor::clear);
    connect(tree, &DomTree::attributesChanged, this, &ValueEditor::lookAt);
    connect(tree, &DomTree::childChanged, this, [this](int, int nodeId) { lookAt(nodeId); });
    connect(tree, &DomTree::documentReset, this, &ValueEditor::lookAtAll);
}

std::optional<QString> ValueEditor::valueIn(const Place &place) const
{
    const DomNode *node = m_tree->node(m_tree->nodeOf(place.node));
    if (!node)
        return std::nullopt;
    if (place.attribute.isEmpty())
        return given(node->value);
    const auto attribute =
            std::ranges::find(node->attributes, place.attribute, &DomAttribute::name);
    return attribute == node->attributes.cend() ? std::nullopt
                                                : std::optional(given(attribute->value));
}

std::optional<ValueEditor::Place> ValueEditor::placeOf(const SourcePlace &place) const
{
    const DomNode *node = m_tree->node(place.node);
    if (!node || node->backendId == 0)
        return std::nullopt;
    return Place{node->backendId, place.attribute};
}

int ValueEditor::elementOf(const Place &place) const
{
    const DomNode *node = m_tree->node(m_tree->nodeOf(place.node));
    if (!node)
        return 0;
    return node->type == DomNode::Element ? node->id : node->parent;
}

void ValueEditor::change(const SourcePlace &wished, const QString &value)
{
    const auto place = placeOf(wished);
    const auto present = place ? valueIn(*place) : std::nullopt;
    if (!present)
        return;
    const auto known = m_values.constFind(*place);
    const QString original = known == m_values.cend() ? *present : known->original;
    const QString wanted = known == m_values.cend() ? *present : known->wanted;
    if (value == wanted)
        return;
    const auto orOriginal = [&](const QString &text) {
        return text == original ? QString() : text;
    };
    const bool isNewStep = m_steps->changed(
            place->node, u"value "_s + place->attribute, orOriginal(wanted),
            orOriginal(given(value)),
            [this, place = *place](const QString &before) { restore(place, before); });
    if (isNewStep)
        remember(*place, *present).kept = *present;
    set(*place, given(value));
}

void ValueEditor::undo(const SourcePlace &wished)
{
    const auto place = placeOf(wished);
    if (const auto known = place ? m_values.constFind(*place) : m_values.cend();
        known != m_values.cend()) {
        change(wished, QString(known->original));
    }
}

void ValueEditor::putBack(const SourcePlace &wished)
{
    const auto place = placeOf(wished);
    const auto known = place ? m_values.constFind(*place) : m_values.cend();
    if (known == m_values.cend() || known->remark != SourceRemark::Replaced)
        return;
    m_steps->endStep();
    change(wished, QString(known->replaced));
    m_steps->endStep();
}

void ValueEditor::restore(const Place &place, const QString &before)
{
    const auto known = m_values.constFind(place);
    if (!before.isNull())
        set(place, before);
    else if (known != m_values.cend())
        set(place, QString(known->original));
}

ValueEditor::Value &ValueEditor::remember(const Place &place, const QString &present)
{
    const auto known = m_values.find(place);
    if (known != m_values.end())
        return *known;
    return *m_values.insert(
            place, {.original = present, .wanted = present, .present = present, .kept = present});
}

void ValueEditor::set(const Place &place, const QString &value)
{
    const auto present = valueIn(place);
    if (!present)
        return;
    Value &known = remember(place, *present);
    known.wanted = value;
    known.wished = true;
    emit elementChanged(elementOf(place));
    sendNext();
}

std::optional<QString> ValueEditor::value(const SourcePlace &wished) const
{
    const auto place = placeOf(wished);
    if (!place)
        return std::nullopt;
    const auto known = m_values.constFind(*place);
    return known == m_values.cend() ? valueIn(*place) : known->wanted;
}

bool ValueEditor::isSettled() const
{
    return !m_underWay && std::ranges::none_of(m_values, &Value::wished);
}

bool ValueEditor::isChanged(int elementId) const
{
    for (auto it = m_values.cbegin(); it != m_values.cend(); ++it) {
        if (it->wanted != it->original && elementOf(it.key()) == elementId)
            return true;
    }
    return false;
}

void ValueEditor::clear()
{
    m_values.clear();
    m_underWay.reset();
    emit settled();
}

void ValueEditor::lookAt(int nodeId)
{
    const DomNode *node = m_tree->node(nodeId);
    if (!node)
        return;
    const auto places = m_values.keys();
    for (const Place &place : places) {
        if (place.node == node->backendId)
            look(place);
    }
}

// The document was read again: everything has new ids, and may have changed meanwhile.
void ValueEditor::lookAtAll()
{
    const auto places = m_values.keys();
    for (const Place &place : places) {
        look(place);
        emit elementChanged(elementOf(place));
        if (m_values.value(place).remark)
            tellRemark(place);
    }
    sendNext();
}

// Whether the page did something to a place that was changed.
void ValueEditor::look(const Place &place)
{
    const auto present = valueIn(place);
    Value &known = m_values[place];
    if (!present || known.present == *present)
        return;
    known.present = *present;
    if (*present == known.written)
        return;
    const bool wasTyped = known.wanted != known.original;
    // The page has changed its own part, so that is what it had there.
    known.original = *present;
    known.kept = *present;
    if (!known.wished) {
        // Its last word counts, or the two would go on changing it for ever.
        if (wasTyped)
            known.replaced = known.wanted;
        known.wanted = *present;
        if (wasTyped)
            setRemark(place, SourceRemark::Replaced);
    }
    emit elementChanged(elementOf(place));
    forgetIfUnchanged(place);
}

void ValueEditor::forgetIfUnchanged(const Place &place)
{
    const auto known = m_values.constFind(place);
    const bool settled =
            known != m_values.cend() && !known->wished && m_underWay != place && !known->remark;
    if (settled && known->wanted == known->original && known->present == known->original)
        m_values.erase(known);
}

void ValueEditor::sendNext()
{
    if (m_underWay)
        return;
    const auto next =
            std::ranges::find_if(m_values, [](const Value &value) { return value.wished; });
    if (next == m_values.end())
        return;
    const Place place = next.key();
    m_underWay = place;
    // What the page had there itself is fine in any case.
    if (!isAddressAttribute(place.attribute) || next->wanted == next->original) {
        setRemark(place, std::nullopt);
        send(place, next->wanted);
        return;
    }
    m_inspector->isAddress(m_tree->nodeOf(place.node), next->wanted, this,
                           [this, address = next->wanted](bool makesSense) {
                               onAddressChecked(address, makesSense);
                           });
}

void ValueEditor::send(const Place &place, const QString &value)
{
    Value &known = m_values[place];
    known.wished = false;
    known.written = value;
    const auto answered = [this](bool ok) { onAnswer(ok); };
    const int nodeId = m_tree->nodeOf(place.node);
    if (place.attribute.isEmpty())
        m_inspector->setText(nodeId, known.written, this, answered);
    else
        m_inspector->setAttribute(nodeId, place.attribute, known.written, this, answered);
}

// While an address makes no sense, the page has the one from before. "https" on the way to
// "https://" is an address too, so the last one that made sense would be of no use.
void ValueEditor::onAddressChecked(const QString &address, bool makesSense)
{
    // The page may have gone meanwhile.
    if (!m_underWay)
        return;
    const Place place = *m_underWay;
    const auto known = m_values.find(place);
    // Something newer counts instead.
    if (known != m_values.end() && known->wanted == address) {
        setRemark(place,
                  makesSense                      ? std::nullopt
                          : isBareScheme(address) ? std::optional(SourceRemark::NoSite)
                                                  : std::optional(SourceRemark::NoAddress));
        const QString value = makesSense ? address : known->kept;
        if (value != known->present) {
            send(place, value);
            return;
        }
        known->wished = false;
        known->written = value;
    }
    m_underWay.reset();
    sendNext();
    if (isSettled())
        emit settled();
}

void ValueEditor::setRemark(const Place &place, std::optional<SourceRemark::Kind> kind)
{
    const auto known = m_values.find(place);
    if (known == m_values.end())
        return;
    const bool hadOne = std::exchange(known->remark, kind).has_value();
    if (hadOne || kind)
        tellRemark(place);
}

void ValueEditor::tellRemark(const Place &place)
{
    const Value known = m_values.value(place);
    const SourcePlace now{m_tree->nodeOf(place.node), place.attribute};
    const bool isReplaced = known.remark == SourceRemark::Replaced;
    emit remarked(now,
                  known.remark
                          ? std::optional(SourceRemark{now, *known.remark,
                                                       isReplaced ? known.replaced : known.wanted})
                          : std::nullopt);
}

void ValueEditor::onAnswer(bool ok)
{
    // The page may have gone meanwhile.
    if (!m_underWay)
        return;
    const Place place = *std::exchange(m_underWay, std::nullopt);
    const auto known = m_values.find(place);
    if (known != m_values.end()) {
        // A page that refuses keeps what it has, unless something newer was wished.
        if (!ok && !known->wished) {
            known->wanted = known->present;
            emit elementChanged(elementOf(place));
        }
        forgetIfUnchanged(place);
    }
    sendNext();
    if (isSettled())
        emit settled();
}

} // namespace wakaba
