// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "stylemodel.h"

#include "csscolor.h"
#include "editsteps.h"
#include "pageinspector.h"

#include <QJsonArray>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <optional>
#include <utility>

namespace wakaba {

using namespace Qt::StringLiterals;

// Longer than most pages take to move a value with a transition.
constexpr std::chrono::milliseconds LookAgainAfter{600};

struct StyleModel::Reading
{
    int selection = 0;
    int nodeId = 0;
    std::optional<QJsonObject> node;
    std::optional<PageInspector::Styles> computed;
    std::optional<QStringList> automatic;
};

static bool hasAttribute(const QJsonObject &node, QLatin1StringView name)
{
    // Names and values by turns.
    const QJsonArray attributes = node.value("attributes"_L1).toArray();
    for (qsizetype i = 0; i < attributes.size(); i += 2) {
        if (attributes[i] == name)
            return true;
    }
    return false;
}

static QString kindName(StyleValue::Kind kind)
{
    switch (kind) {
    case StyleValue::Kind::Number:
        return u"number"_s;
    case StyleValue::Kind::Color:
        return u"color"_s;
    case StyleValue::Kind::Text:
        break;
    }
    return u"text"_s;
}

StyleModel::StyleModel(PageInspector *inspector, EditSteps *steps, QObject *parent)
    : QAbstractListModel(parent),
      m_inspector(inspector),
      m_steps(steps),
      m_editor(inspector->client(), [inspector](int nodeId, const QObject *context, auto done) {
          inspector->removeEmptyStyle(nodeId, context, std::move(done));
      })
{
    m_nextLook.setSingleShot(true);
    m_nextLook.setInterval(LookAgainAfter);
    connect(&m_nextLook, &QTimer::timeout, this, &StyleModel::refresh);
    connect(inspector, &PageInspector::nodeIdChanged, this, &StyleModel::select);
    connect(inspector, &PageInspector::stylesReadyChanged, this, &StyleModel::select);
    connect(inspector, &PageInspector::documentRead, &m_editor, &StyleEditor::renewNodeIds);
    connect(inspector, &PageInspector::idsExpired, &m_editor, &StyleEditor::expireNodeIds);
    connect(inspector, &PageInspector::pageLeft, &m_editor, &StyleEditor::clear);
    connect(inspector, &PageInspector::domEvent, this, &StyleModel::onDomEvent);
    connect(inspector, &PageInspector::boxChanged, this, &StyleModel::onBoxChanged);
    connect(&m_editor, &StyleEditor::nodeChanged, this, &StyleModel::elementChanged);
    connect(&m_editor, &StyleEditor::settled, this, &StyleModel::onSettled);
    select();
}

int StyleModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant StyleModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};

    const StyleRow &row = m_rows.at(index.row());
    switch (role) {
    case PropertyRole:
        return row.property;
    case ValueRole:
        return row.value.text;
    case KindRole:
        return kindName(row.value.kind);
    case NumberRole:
        return row.value.number;
    case UnitRole:
        return row.value.unit;
    case ColorRole:
        return row.value.color;
    case PreviousRole:
        return previousOf(row.property).value_or(StyleValue()).text;
    case InsistsRole:
        return m_insisting.contains(row.property);
    }
    return {};
}

QHash<int, QByteArray> StyleModel::roleNames() const
{
    return {
            {PropertyRole, "property"}, {ValueRole, "value"},     {KindRole, "kind"},
            {NumberRole, "number"},     {UnitRole, "unit"},       {ColorRole, "color"},
            {PreviousRole, "previous"}, {InsistsRole, "insists"},
    };
}

void StyleModel::choose()
{
    m_steps->endStep();
    chooseShown();
}

void StyleModel::chooseShown()
{
    if (m_nodeId == 0)
        return;
    // Another element that is being read must not take its place.
    ++m_selection;
    emit chosen(m_nodeId);
}

void StyleModel::setNumber(int row, double value)
{
    if (!isRow(row) || !std::isfinite(value))
        return;
    const StyleRow &shown = m_rows.at(row);
    if (shown.value.kind == StyleValue::Kind::Number) {
        const double allowed = std::max(value, smallestNumber(shown.property));
        changeTo(row, numberValue(allowed, shown.value.unit));
    }
}

void StyleModel::setColor(int row, const QString &color)
{
    const auto parsed = parseQtHex(color);
    if (!isRow(row) || !parsed || m_rows.at(row).value.kind != StyleValue::Kind::Color)
        return;
    changeTo(row, colorValue(*parsed));
}

void StyleModel::undo(int row)
{
    if (!isRow(row))
        return;
    const StyleRow shown = m_rows.at(row);
    const auto previous = previousOf(shown.property);
    if (!previous)
        return;
    choose();
    noteStep(shown, {});
    m_steps->endStep();
    showWish(row, *previous);
    m_editor.undo(m_element, shown.property);
}

// The value of a row is about to change. What the page itself has there is a null text.
void StyleModel::noteStep(const StyleRow &shown, const QString &after)
{
    const QList<StyleChange> changes = m_editor.changes(m_element);
    const auto before = std::ranges::find(changes, shown.property, &StyleChange::property);
    const auto change = before == changes.cend() ? std::nullopt : std::optional(*before);
    m_steps->changed(m_element, "style "_L1 + shown.property, change ? change->value : QString(),
                     after,
                     [this, element = m_element, property = shown.property,
                      change](const QString &) { restore(element, property, change); });
}

// Gives a property back the change it had before, or none. Its element may not be shown.
void StyleModel::restore(int element, const QString &property,
                         const std::optional<StyleChange> &change)
{
    const auto shown = std::ranges::find(m_rows, property, &StyleRow::property);
    if (element == m_element && shown != m_rows.cend()) {
        const auto value =
                change ? std::optional(readStyleValue(change->value)) : previousOf(property);
        if (value)
            showWish(int(shown - m_rows.begin()), *value);
    }
    if (change)
        m_editor.change(element, *change);
    else
        m_editor.undo(element, property);
}

std::optional<StyleValue> StyleModel::previousOf(const QString &property) const
{
    const QList<StyleChange> changes = m_editor.changes(m_element);
    const auto it = std::ranges::find(changes, property, &StyleChange::property);
    return it == changes.cend() ? std::nullopt : std::optional(it->previous);
}

// The element shown before stays until everything about the new one is known.
void StyleModel::select()
{
    ++m_selection;
    const int nodeId = m_inspector->nodeId();
    if (nodeId == 0) {
        showNothing();
        return;
    }
    if (!m_inspector->stylesReady())
        return;
    // Back to it before another one was shown. Its rows stay, somebody may be dragging one.
    if (nodeId == m_nodeId) {
        refresh();
        return;
    }

    const auto reading = std::make_shared<Reading>();
    reading->selection = m_selection;
    reading->nodeId = nodeId;
    const auto showWhenComplete = [this, reading] {
        if (reading->selection == m_selection && m_inspector->isCurrentNode(reading->nodeId)
            && reading->node && reading->computed
            && reading->automatic) {
            show(*reading);
        }
    };

    const auto keepNode = [reading, showWhenComplete](const ProtocolReply &reply) {
        if (reply.ok())
            reading->node = reply.result.value("node"_L1).toObject();
        showWhenComplete();
    };
    m_inspector->client()->request(u"DOM.describeNode"_s, {{u"nodeId"_s, nodeId}}, this, keepNode);
    m_inspector->computedStyles(nodeId, this, [reading, showWhenComplete](const auto &computed) {
        reading->computed = computed;
        showWhenComplete();
    });
    // Without an answer a size counts as automatic: better not shown than wrong.
    const auto keepAutomatic = [reading, showWhenComplete](const auto &automatic) {
        reading->automatic = automatic.value_or(possiblyAutomaticProperties());
        showWhenComplete();
    };
    m_inspector->automaticProperties(nodeId, possiblyAutomaticProperties(), this, keepAutomatic);
}

void StyleModel::show(const Reading &reading)
{
    beginResetModel();
    m_nodeId = reading.nodeId;
    m_element = reading.node->value("backendNodeId"_L1).toInt();
    m_automatic = *reading.automatic;

    QStringList changed;
    for (const StyleChange &change : m_editor.changes(m_element))
        changed.append(change.property);
    m_rows = styleRows(*reading.computed, m_automatic, changed);
    m_different.clear();
    m_insisting.clear();
    if (!changed.isEmpty())
        m_nextLook.start();
    endResetModel();

    const QString label = reading.node->value("localName"_L1).toString();
    if (std::exchange(m_label, label) != label)
        emit labelChanged();

    // Last, because it may send changes that are still waiting for this element.
    m_editor.setNode(m_element, m_nodeId, hasAttribute(*reading.node, "style"_L1));
}

void StyleModel::showNothing()
{
    if (m_nodeId == 0)
        return;
    beginResetModel();
    m_nodeId = 0;
    m_element = 0;
    m_rows.clear();
    endResetModel();
    m_label.clear();
    emit labelChanged();
}

void StyleModel::changeTo(int row, const StyleValue &value)
{
    const StyleRow shown = m_rows.at(row);
    if (value == shown.value)
        return;
    chooseShown();
    const bool isOriginal = value == previousOf(shown.property);
    noteStep(shown, isOriginal ? QString() : value.text);
    showWish(row, value);
    // Dragged back to where it began: nothing is changed any more.
    if (isOriginal)
        m_editor.undo(m_element, shown.property);
    else
        m_editor.change(m_element, {shown.property, value.text, shown.value});
}

void StyleModel::showWish(int row, const StyleValue &value)
{
    // Choosing may synchronously start a read before the edit itself is published.
    ++m_selection;
    const QString &property = m_rows.at(row).property;
    // A warning confirms an earlier wish, not the optimistic value of a new edit.
    m_different.remove(property);
    m_insisting.remove(property);
    setValue(row, value);
}

void StyleModel::setValue(int row, const StyleValue &value)
{
    m_rows[row].value = value;
    emit dataChanged(
            index(row), index(row),
            {ValueRole, KindRole, NumberRole, UnitRole, ColorRole, PreviousRole, InsistsRole});
}

void StyleModel::onSettled(int element)
{
    if (element != m_element || m_rows.isEmpty())
        return;
    // A refused change is forgotten, and with it the value before it.
    emit dataChanged(index(0), index(rowCount() - 1), {PreviousRole});
    refresh();
}

void StyleModel::onDomEvent(const QString &method, const QJsonObject &params)
{
    m_editor.onDomEvent(method, params);
    const bool touchesShown = method == "DOM.inlineStyleInvalidated"_L1
            ? params.value("nodeIds"_L1).toArray().contains(m_nodeId)
            : (method == "DOM.attributeModified"_L1 || method == "DOM.attributeRemoved"_L1)
                    && params.value("nodeId"_L1).toInt() == m_nodeId;
    if (touchesShown)
        refresh();
}

// Shows what the page really uses. While a change is on its way the wished value stays,
// and the end of the change leads here again.
// A window that is resized or a picture that arrives changes sizes without touching the
// element.
void StyleModel::onBoxChanged()
{
    const QSizeF size = m_inspector->box().size();
    if (std::exchange(m_boxSize, size) != size)
        refresh();
}

void StyleModel::refresh()
{
    if (m_nodeId == 0 || !m_editor.isSettled(m_element))
        return;
    if (m_refreshing) {
        m_refreshAgain = true;
        return;
    }
    m_refreshing = true;
    m_refreshAgain = false;
    const int element = m_element;
    const int selection = m_selection;
    struct Refresh
    {
        bool computedRead = false;
        bool automaticRead = false;
        std::optional<PageInspector::Styles> computed;
        QStringList automatic;
    };
    const auto reading = std::make_shared<Refresh>();
    const auto finish = [this, reading, element, selection] {
        if (!reading->computedRead || !reading->automaticRead)
            return;
        m_refreshing = false;
        if (element == m_element && reading->computed && m_editor.isSettled(element)) {
            if (selection == m_selection) {
                reconcileRows(*reading->computed, reading->automatic);
                compareWithWishes(*reading->computed);
            } else {
                // A newer edit may already have settled while this answer was coming.
                m_refreshAgain = true;
            }
        }
        if (m_refreshAgain)
            refresh();
    };
    m_inspector->computedStyles(m_nodeId, this, [reading, finish](const auto &computed) {
        reading->computed = computed;
        reading->computedRead = true;
        finish();
    });
    m_inspector->automaticProperties(m_nodeId, possiblyAutomaticProperties(), this,
                                    [reading, finish](const auto &automatic) {
        reading->automatic = automatic.value_or(possiblyAutomaticProperties());
        reading->automaticRead = true;
        finish();
    });
}

void StyleModel::reconcileRows(const PageInspector::Styles &computed, const QStringList &automatic)
{
    m_automatic = automatic;
    QStringList changed;
    for (const StyleChange &change : m_editor.changes(m_element))
        changed.append(change.property);
    const QList<StyleRow> wanted = styleRows(computed, automatic, changed);
    for (int row = 0; row < wanted.size(); ++row) {
        if (row < m_rows.size() && m_rows.at(row).property != wanted.at(row).property) {
            const auto found = std::find_if(m_rows.cbegin() + row, m_rows.cend(),
                                           [&](const auto &old) {
                return old.property == wanted.at(row).property;
            });
            if (found != m_rows.cend()) {
                const int count = int(found - m_rows.cbegin()) - row;
                beginRemoveRows({}, row, row + count - 1);
                m_rows.remove(row, count);
                endRemoveRows();
            }
        }
        if (row >= m_rows.size() || m_rows.at(row).property != wanted.at(row).property) {
            beginInsertRows({}, row, row);
            m_rows.insert(row, wanted.at(row));
            endInsertRows();
        } else if (m_rows.at(row).value != wanted.at(row).value) {
            setValue(row, wanted.at(row).value);
        }
    }
    if (m_rows.size() > wanted.size()) {
        beginRemoveRows({}, int(wanted.size()), int(m_rows.size()) - 1);
        m_rows.remove(wanted.size(), m_rows.size() - wanted.size());
        endRemoveRows();
    }
}

void StyleModel::compareWithWishes(const QHash<QString, QString> &computed)
{
    QSet<QString> different;
    for (const StyleChange &change : m_editor.changes(m_element)) {
        if (styleValueOf(change.property, computed, m_automatic).text != change.value)
            different.insert(change.property);
    }
    const QSet<QString> insisting = different & std::exchange(m_different, different);
    if (insisting != different)
        m_nextLook.start();
    if (std::exchange(m_insisting, insisting) != insisting)
        emit dataChanged(index(0), index(rowCount() - 1), {InsistsRole});
}

} // namespace wakaba
