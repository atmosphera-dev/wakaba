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
        return isShownProperty(row.property) ? previousOf(row.property).value_or(StyleValue()).text
                                             : QString();
    case InsistsRole:
        return m_insisting.contains(row.property);
    case PiecesRole:
        return pieces(row);
    case EditedRole:
        return m_edited == row.property ? m_drafts.value(row.property).piece : -1;
    case ProblemRole:
        return m_drafts.value(row.property).problem;
    case ChangedRole:
        return changeOf(row.property).has_value();
    }
    return {};
}

QHash<int, QByteArray> StyleModel::roleNames() const
{
    return {
            {PropertyRole, "property"}, {ValueRole, "value"},     {KindRole, "kind"},
            {NumberRole, "number"},     {UnitRole, "unit"},       {ColorRole, "color"},
            {PreviousRole, "previous"}, {InsistsRole, "insists"}, {PiecesRole, "pieces"},
            {EditedRole, "edited"},     {ProblemRole, "problem"}, {ChangedRole, "changed"},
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

void StyleModel::setPieceNumber(int row, int piece, double value)
{
    if (!isRow(row) || !std::isfinite(value))
        return;
    const StyleRow &shown = m_rows.at(row);
    QList<StylePiece> changed = stylePieces(shown.value);
    if (piece < 0 || piece >= changed.size() || changed.at(piece).unit.isEmpty())
        return;
    const QString unit = changed.at(piece).unit;
    changed[piece].text = numberValue(std::max(value, smallestNumber(shown.property)), unit)
                                  .text.chopped(unit.size());
    changeTo(row, readStyleValue(joined(changed)));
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
    if (!previous && !m_drafts.contains(shown.property))
        return;
    endEdit();
    choose();
    forgetDraft(shown.property);
    if (!previous)
        return;
    noteStep(shown.property, {});
    m_steps->endStep();
    showWish(row, *previous);
    m_editor.undo(m_element, shown.property);
}

// A property is about to change. What the page itself has there is a null text.
void StyleModel::noteStep(const QString &property, const QString &after)
{
    const auto change = changeOf(property);
    m_steps->changed(m_element, "style "_L1 + property, change ? change->value : QString(), after,
                     [this, element = m_element, property, change](const QString &) {
                         restore(element, property, change);
                     });
}

// Gives a property back the change it had before, or none. Its element may not be shown.
void StyleModel::restore(int element, const QString &property,
                         const std::optional<StyleChange> &change)
{
    const int row = rowOf(property);
    if (element == m_element)
        forgetDraft(property);
    if (element == m_element && isRow(row)) {
        const auto value = change ? std::optional(typedStyleValue(change->value, m_rows[row].value))
                                  : previousOf(property);
        if (value)
            showWish(row, *value);
    }
    if (change)
        m_editor.change(element, *change);
    else
        m_editor.undo(element, property);
}

std::optional<StyleChange> StyleModel::changeOf(const QString &property) const
{
    const QList<StyleChange> changes = m_editor.changes(m_element);
    const auto it = std::ranges::find(changes, property, &StyleChange::property);
    return it == changes.cend() ? std::nullopt : std::optional(*it);
}

std::optional<StyleValue> StyleModel::previousOf(const QString &property) const
{
    const auto change = changeOf(property);
    return change ? std::optional(change->previous) : std::nullopt;
}

int StyleModel::rowOf(const QString &property) const
{
    const auto it = std::ranges::find(m_rows, property, &StyleRow::property);
    return it == m_rows.cend() ? -1 : int(it - m_rows.cbegin());
}

QVariantList StyleModel::pieces(const StyleRow &row) const
{
    const auto draft = m_drafts.constFind(row.property);
    const bool hasDraft = draft != m_drafts.cend();
    const QList<StylePiece> pieces = hasDraft ? draft->pieces : stylePieces(row.value);
    QVariantList list;
    for (qsizetype i = 0; i < pieces.size(); ++i) {
        bool isNumber = false;
        const double number = pieces[i].text.toDouble(&isNumber);
        list.append(QVariantMap{
                {u"text"_s, pieces[i].text},
                {u"unit"_s, unitOf(pieces[i])},
                {u"number"_s, number},
                {u"isNumber"_s, isNumber && !pieces[i].unit.isEmpty()},
                {u"wrong"_s, hasDraft && draft->piece == i && !draft->problem.isEmpty()},
        });
    }
    return list;
}

// The rows of an element as the page tells it, with the lines that somebody added.
QList<StyleRow> StyleModel::rowsOf(const QHash<QString, QString> &computed) const
{
    const QList<StyleChange> changes = m_editor.changes(m_element);
    QStringList needed = m_drafts.keys();
    for (const StyleChange &change : changes)
        needed.append(change.property);
    QList<StyleRow> rows = styleRows(computed, m_automatic, needed);
    for (const StyleChange &change : changes) {
        const bool isInLine = m_line && m_line->change->property == change.property;
        if (!isShownProperty(change.property) && !isInLine)
            rows.append({change.property, typedStyleValue(change.value, {})});
    }
    return rows;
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
    m_computed = *reading.computed;
    forgetTyping();
    m_rows = rowsOf(*reading.computed);
    m_different.clear();
    m_insisting.clear();
    if (!m_editor.changes(m_element).isEmpty())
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
    forgetTyping();
    endResetModel();
    m_label.clear();
    emit labelChanged();
}

void StyleModel::changeTo(int row, const StyleValue &value)
{
    const StyleRow shown = m_rows.at(row);
    const bool hadDraft = m_drafts.contains(shown.property);
    forgetDraft(shown.property);
    if (value != shown.value || hadDraft)
        writeTo(row, value);
}

void StyleModel::writeTo(int row, const StyleValue &value)
{
    const StyleRow shown = m_rows.at(row);
    chooseShown();
    const auto previous = previousOf(shown.property);
    const bool isOriginal = value == (previous ? *previous : shown.value);
    noteStep(shown.property, isOriginal ? QString() : value.text);
    showWish(row, value);
    // Back to where it began: nothing is changed any more.
    if (!isOriginal) {
        m_editor.change(m_element,
                        {shown.property, value.text, shown.value, !isAsThePageTellsIt(value)});
    } else if (previous) {
        m_editor.undo(m_element, shown.property);
    }
}

QVariant StyleModel::startEdit(int row, int piece)
{
    endEdit();
    if (!isRow(row))
        return {};
    const StyleRow &shown = m_rows.at(row);
    const auto known = m_drafts.constFind(shown.property);
    Draft draft = known != m_drafts.cend()
            ? *known
            : Draft{.pieces = stylePieces(shown.value), .before = changeOf(shown.property)};
    if (piece < 0 || piece >= draft.pieces.size())
        return {};
    draft.piece = piece;
    const QString text = draft.pieces.at(piece).text;
    m_drafts.insert(shown.property, draft);
    m_edited = shown.property;
    choose();
    tellDraft(*m_edited);
    emit editingChanged();
    return text;
}

QString StyleModel::startLine()
{
    endEdit();
    if (m_nodeId == 0)
        return {};
    if (!m_line)
        m_line.emplace();
    m_edited = QString();
    choose();
    emit lineChanged();
    emit editingChanged();
    return m_line->text;
}

void StyleModel::edit(const QString &text)
{
    if (!m_edited)
        return;
    if (m_edited->isEmpty())
        editLine(text);
    else
        editPiece(text);
}

void StyleModel::editPiece(const QString &text)
{
    const QString property = *m_edited;
    Draft &draft = m_drafts[property];
    draft.pieces[draft.piece].text = text;
    // An empty field is about to be filled, so there is nothing to complain about.
    draft.asked = !text.trimmed().isEmpty();
    if (!draft.asked)
        draft.problem.clear();
    const QString value = joined(draft.pieces);
    tellDraft(property);
    if (text.trimmed().isEmpty())
        return;
    m_inspector->checkStyle(m_nodeId, property, value, this,
                            [this, element = m_element, property, value](bool, bool fits) {
                                if (element == m_element)
                                    onPieceChecked(property, value, fits);
                            });
}

// What is wrong with a value of this property; see ProblemRole.
static QString problemWith(const QString &property, const StyleValue &shown)
{
    if (property.endsWith("color"_L1) || shown.kind == StyleValue::Kind::Color)
        return u"color"_s;
    return shown.kind == StyleValue::Kind::Number ? u"size"_s : u"value"_s;
}

void StyleModel::onPieceChecked(const QString &property, const QString &value, bool fits)
{
    const auto draft = m_drafts.find(property);
    const int row = rowOf(property);
    // Something newer was typed, or it was taken back.
    if (draft == m_drafts.end() || !draft->asked || joined(draft->pieces) != value || row < 0)
        return;
    draft->asked = false;
    draft->problem = fits ? QString() : problemWith(property, m_rows.at(row).value);
    if (fits)
        writeTo(row, typedStyleValue(value, m_rows.at(row).value));
    else
        noteStep(property, value);
    if (fits && m_edited != property)
        forgetDraft(property);
    tellDraft(property);
}

void StyleModel::editLine(const QString &text)
{
    m_line->text = text;
    const StyleLine line = readStyleLine(text);
    m_line->asked = !line.property.isEmpty() && !line.value.isEmpty();
    if (!m_line->asked)
        m_line->problem.clear();
    emit lineChanged();
    if (line.property.isEmpty() || line.value.isEmpty())
        return;
    m_inspector->checkStyle(m_nodeId, line.property, line.value, this,
                            [this, element = m_element, text](bool isKnown, bool fits) {
                                if (element == m_element)
                                    onLineChecked(text, isKnown, fits);
                            });
}

void StyleModel::onLineChecked(const QString &text, bool isKnown, bool fits)
{
    if (!m_line || !m_line->asked || m_line->text != text)
        return;
    const StyleLine line = readStyleLine(text);
    m_line->asked = false;
    m_line->problem = fits ? QString()
            : isKnown ? problemWith(line.property, readStyleValue(m_computed.value(line.property)))
                      : u"property"_s;
    if (fits)
        changeByLine(line);
    if (fits && m_edited != QString()) {
        m_line.reset();
        refresh();
    }
    emit lineChanged();
}

void StyleModel::changeByLine(const StyleLine &line)
{
    chooseShown();
    const std::shared_ptr<LineChange> change = m_line->change;
    if (change->property != line.property) {
        takeBackLine(*change);
        *change = {line.property, changeOf(line.property)};
    }
    m_steps->changed(m_element, u"line"_s, {}, line.property + u": "_s + line.value,
                     [this, element = m_element, change](const QString &) {
                         if (element == m_element && m_line && m_line->change == change) {
                             m_line.reset();
                             emit lineChanged();
                         }
                         restore(element, change->property, change->before);
                     });
    const int row = rowOf(line.property);
    const StyleValue shown =
            isRow(row) ? m_rows.at(row).value : readStyleValue(m_computed.value(line.property));
    const StyleValue value = typedStyleValue(line.value, shown);
    ++m_selection;
    if (isRow(row)) {
        forgetDraft(line.property);
        showWish(row, value);
    }
    m_editor.change(m_element, {line.property, value.text, shown, !isAsThePageTellsIt(value)});
}

void StyleModel::takeBackLine(const LineChange &change)
{
    if (!change.property.isEmpty())
        restore(m_element, change.property, change.before);
}

void StyleModel::endEdit()
{
    if (!m_edited)
        return;
    const QString property = *std::exchange(m_edited, std::nullopt);
    m_steps->endStep();
    if (!property.isEmpty()) {
        const Draft draft = m_drafts.value(property);
        const bool isEmpty = draft.pieces.at(draft.piece).text.trimmed().isEmpty();
        // What makes no sense stays, with its problem. The page may still have to say so.
        if (isEmpty || (!draft.asked && draft.problem.isEmpty()))
            m_drafts.remove(property);
        tellDraft(property);
    } else if (m_line->text.trimmed().isEmpty()) {
        takeBackLine(*m_line->change);
        m_line.reset();
        emit lineChanged();
    } else if (!m_line->asked && m_line->problem.isEmpty()) {
        const StyleLine line = readStyleLine(m_line->text);
        if (line.value.isEmpty())
            m_line->problem = u"line"_s;
        else
            m_line.reset();
        refresh();
        emit lineChanged();
    }
    emit editingChanged();
}

void StyleModel::cancelEdit()
{
    if (!m_edited)
        return;
    const QString property = *std::exchange(m_edited, std::nullopt);
    if (property.isEmpty()) {
        const LineChange change = *m_line->change;
        m_line.reset();
        // Back to how the step began, so there is none.
        m_steps->changed(m_element, u"line"_s, {}, {}, {});
        takeBackLine(change);
        emit lineChanged();
    } else {
        const auto before = m_drafts.value(property).before;
        const QString text = before ? before->value : QString();
        m_steps->changed(m_element, "style "_L1 + property, text, text, {});
        restore(m_element, property, before);
    }
    m_steps->endStep();
    emit editingChanged();
}

void StyleModel::undoLine()
{
    if (!m_line)
        return;
    if (m_edited == QString()) {
        cancelEdit();
        return;
    }
    const LineChange change = *m_line->change;
    m_line.reset();
    choose();
    if (!change.property.isEmpty()) {
        noteStep(change.property, change.before ? change.before->value : QString());
        m_steps->endStep();
        takeBackLine(change);
    }
    emit lineChanged();
}

void StyleModel::tellDraft(const QString &property)
{
    const int row = rowOf(property);
    if (row >= 0)
        emit dataChanged(index(row), index(row), {PiecesRole, EditedRole, ProblemRole});
}

void StyleModel::forgetDraft(const QString &property)
{
    // Whoever types there goes on.
    if (m_edited != property && m_drafts.remove(property))
        tellDraft(property);
}

// Another element is shown.
void StyleModel::forgetTyping()
{
    m_drafts.clear();
    if (std::exchange(m_line, std::nullopt))
        emit lineChanged();
    if (std::exchange(m_edited, std::nullopt))
        emit editingChanged();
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
    emit dataChanged(index(row), index(row),
                     {ValueRole, KindRole, NumberRole, UnitRole, ColorRole, PreviousRole,
                      InsistsRole, PiecesRole, EditedRole, ProblemRole, ChangedRole});
}

void StyleModel::onSettled(int element)
{
    if (element != m_element || m_rows.isEmpty())
        return;
    // A refused change is forgotten, and with it the value before it.
    emit dataChanged(index(0), index(rowCount() - 1), {PreviousRole, ChangedRole});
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
    m_computed = computed;
    const QList<StyleRow> wanted = rowsOf(computed);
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
        const QString present = styleValueOf(change.property, computed, m_automatic).text;
        // Of "2em" it is only known that something should be different now.
        const bool isTaken = change.inOtherWords || !isShownProperty(change.property)
                ? present != change.previous.text
                : false;
        if (!present.isEmpty() && present != change.value && !isTaken)
            different.insert(change.property);
    }
    const QSet<QString> insisting = different & std::exchange(m_different, different);
    if (insisting != different)
        m_nextLook.start();
    if (std::exchange(m_insisting, insisting) != insisting)
        emit dataChanged(index(0), index(rowCount() - 1), {InsistsRole});
}

} // namespace wakaba
