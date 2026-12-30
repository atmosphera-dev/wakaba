// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sourcelines.h"

#include "sourcetidy.h"

#include <algorithm>
#include <utility>
#include <functional>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

// What is still on the page although something else is written there.
QString keptThing(const DomNode &node, const QString &attribute)
{
    if (attribute == "href"_L1)
        return node.name == "a"_L1 || node.name == "area"_L1
                ? u"Your old link still works."_s
                : u"The page still uses the old one."_s;
    return node.name == "img"_L1 ? u"Your old picture stays."_s
                                 : u"The page still uses the old one."_s;
}

SourceSpan draftSpan(SourceSpan::Kind kind, const SourceDraft &draft)
{
    return {.kind = kind,
            .text = asTyped(draft.text),
            .place = draft.place,
            .start = draft.before.size(),
            .length = draft.text.size()};
}

bool isText(const DomNode &node)
{
    return node.type == DomNode::Text || node.type == DomNode::CData;
}

// Browser parts inside an element are not in the page's source.
bool isPageContent(const DomNode &node)
{
    return node.link != DomNode::BrowserShadowRoot && node.link != DomNode::PseudoElement;
}

// The page's own shadow trees are written the way HTML writes them.
QString tagName(const DomNode &node)
{
    return node.link == DomNode::ShadowRoot ? u"template"_s : node.name;
}

QString closingTag(const DomNode &node)
{
    return "</"_L1 + tagName(node) + u'>';
}

QString foldText(bool open, const QString &label)
{
    return (open ? "- Hide "_L1 : "+ Show "_L1) + label;
}

void addSpan(QList<SourceSpan> &spans, SourceSpan::Kind kind, const QString &text)
{
    if (text.isEmpty())
        return;
    const bool joins = kind == SourceSpan::Tag || kind == SourceSpan::Text;
    if (joins && !spans.isEmpty() && spans.last().kind == kind && spans.last().place.node == 0)
        spans.last().text += text;
    else
        spans.append({kind, text});
}

} // namespace

// Lines exactly as written, and where one node of interest is in them.
struct SourceWriter::Verbatim
{
    QList<QList<SourceSpan>> lines = {QList<SourceSpan>()};
    // The lines with a fold for attributes.
    QSet<int> folds;
    QSet<int> changed;
    int first = -1;
    int last = -1;

    int current() const { return int(lines.size()) - 1; }

    // Calls add for each line of a text, with where it starts, once there is a line for it.
    void addLines(const QString &text,
                  const std::function<void(const QString &line, qsizetype start)> &add)
    {
        qsizetype start = 0;
        for (const QString &line : text.split(u'\n')) {
            if (start > 0)
                lines.append(QList<SourceSpan>());
            add(line, start);
            start += line.size() + 1;
        }
    }
};

QList<SourceRow> SourceWriter::all() const
{
    return m_tree.document() == 0 ? QList<SourceRow>() : rowsOf(m_tree.document(), 0);
}

// Pages can be nested deeper than the stack allows, so this does not recurse.
QList<SourceRow> SourceWriter::rowsOf(int nodeId, int indent) const
{
    struct Task
    {
        int node;
        int indent;
        bool keepsSpace;
        bool closing;
    };

    QList<SourceRow> rows;
    const auto aboveKeepsSpace = [this](int id) {
        return node(id).link == DomNode::Child && whiteSpaceRoot(node(id).parent) != 0;
    };
    QList<Task> tasks{{nodeId, indent, aboveKeepsSpace(nodeId), false}};
    const auto addContents = [&](const DomNode &parent, int contentIndent, bool keepsSpace) {
        const QList<int> contents = contentsOf(parent.id);
        for (auto id = contents.crbegin(); id != contents.crend(); ++id) {
            const bool keeps = keepsSpace && node(*id).link == DomNode::Child;
            tasks.append({*id, contentIndent, keeps, false});
        }
    };

    while (!tasks.isEmpty()) {
        const Task task = tasks.takeLast();
        const DomNode &current = node(task.node);
        if (task.closing) {
            rows.append(closingRow(current, task.indent));
            continue;
        }
        if (isText(current)) {
            rows += textRows(current, task.indent, task.keepsSpace);
            continue;
        }
        if (isHidden(current.id))
            continue;

        if (isWrapper(current.id)) {
            const QList<int> run = wrapperRun(current.id);
            rows.append(wrapperRow(run, task.indent));
            int inner = task.indent;
            if (isOpen(current.id, FoldKind::Wrapper)) {
                for (const int wrapper : run) {
                    rows.append(openingRow(wrapper, inner));
                    tasks.append({wrapper, inner, task.keepsSpace, true});
                    ++inner;
                }
            }
            tasks.append({wrappedElement(run.last()), inner, task.keepsSpace, false});
            continue;
        }

        if (foldsAtFirst(current)) {
            rows.append(foldRow(current, task.indent));
            if (!isOpen(current.id, FoldKind::Contents))
                continue;
        }
        if (current.type == DomNode::Comment) {
            rows += commentRows(current, task.indent);
        } else if (isTransparent(current.id)) {
            if (!current.childrenKnown)
                rows.append(waitingRow(current, task.indent));
            addContents(current, task.indent, false);
        } else if (isVerbatim(current, task.keepsSpace)) {
            rows += verbatimRows(current, task.indent);
        } else {
            rows.append(openingRow(current.id, task.indent));
            if (isOneLine(current))
                continue;
            if (!current.childrenKnown)
                rows.append(waitingRow(current, task.indent + 1));
            tasks.append({current.id, task.indent, task.keepsSpace, true});
            addContents(current, task.indent + 1, task.keepsSpace || keepsWhiteSpace(current));
        }
    }
    return rows;
}

SourceRow SourceWriter::openingRow(int nodeId, int indent) const
{
    const DomNode &opened = node(nodeId);
    SourceRow row{.node = nodeId,
                  .part = SourceRow::Opening,
                  .element = elementOf(nodeId),
                  .indent = indent,
                  .spans = {},
                  .changed = m_state.changed.contains(nodeId)};
    if (addOpeningTag(row.spans, opened, nodeId) > 0)
        addAttributeFold(row, nodeId);
    if (isOneLine(opened)) {
        for (const int child : opened.children)
            addText(row.spans, node(child));
        if (!isVoid(opened) || !opened.children.isEmpty())
            addSpan(row.spans, SourceSpan::Tag, closingTag(opened));
    }
    addRemark(row);
    return row;
}

bool SourceWriter::isOpen(int nodeId, FoldKind kind) const
{
    return m_state.open.contains(foldIdOf(nodeId, kind));
}

bool SourceWriter::isWrapper(int nodeId) const
{
    const DomNode *found = m_tree.node(nodeId);
    return found && !m_state.changed.contains(nodeId) && wakaba::isWrapper(m_tree, *found)
            && whiteSpaceRoot(nodeId) == 0;
}

QList<int> SourceWriter::wrapperRun(int nodeId) const
{
    const bool open = isOpen(nodeId, FoldKind::Wrapper);
    QList<int> run;
    for (int id = nodeId; isWrapper(id) && isOpen(id, FoldKind::Wrapper) == open;
         id = wrappedElement(id)) {
        run.append(id);
    }
    return run;
}

int SourceWriter::wrappedElement(int nodeId) const
{
    const QList<int> &children = node(nodeId).children;
    const auto found = std::find_if(children.cbegin(), children.cend(),
                                    [this](int id) { return node(id).type == DomNode::Element; });
    return found == children.cend() ? 0 : *found;
}

bool SourceWriter::isTransparent(int nodeId) const
{
    const DomNode &found = node(nodeId);
    if (found.type == DomNode::Element)
        return found.name == "html"_L1 && !found.svg && found.parent != 0
                && node(found.parent).type == DomNode::Document;
    return found.type == DomNode::Document || found.link == DomNode::TemplateContent;
}

bool SourceWriter::isHidden(int nodeId) const
{
    const DomNode &found = node(nodeId);
    if (isText(found)) {
        const bool keeps = found.link == DomNode::Child && whiteSpaceRoot(found.parent) != 0;
        return !keeps && isWhiteSpace(found.value) && !draftOf(nodeId) && !isEmptied(found);
    }
    return !isPageContent(found)
            || (found.type != DomNode::Element && found.type != DomNode::Comment
                && found.type != DomNode::Document && found.type != DomNode::Fragment);
}

bool SourceWriter::closesSeparately(int nodeId) const
{
    const DomNode &found = node(nodeId);
    const bool hasTags = found.type == DomNode::Element || found.link == DomNode::ShadowRoot;
    return hasTags && !isTransparent(nodeId) && !isOneLine(found) && verbatimRoot(nodeId) == 0;
}

bool SourceWriter::showsContents(int nodeId) const
{
    if (!m_tree.node(nodeId))
        return false;
    for (int id = nodeId; id != 0; id = node(id).parent) {
        if (!isPageContent(node(id))
            || (foldsAtFirst(node(id)) && !isOpen(id, FoldKind::Contents))) {
            return false;
        }
    }
    return true;
}

QList<int> SourceWriter::contentsOf(int nodeId) const
{
    const DomNode &found = node(nodeId);
    QList<int> contents;
    std::copy_if(found.attached.cbegin(), found.attached.cend(), std::back_inserter(contents),
                 [this](int id) { return isPageContent(node(id)); });
    return contents.isEmpty() ? found.children : contents + found.children;
}

int SourceWriter::whiteSpaceRoot(int nodeId) const
{
    int root = 0;
    for (int id = nodeId; id != 0; id = node(id).parent) {
        if (keepsWhiteSpace(node(id)))
            root = id;
        if (node(id).link != DomNode::Child)
            break;
    }
    return root;
}

int SourceWriter::verbatimRoot(int nodeId) const
{
    const int outermost = whiteSpaceRoot(nodeId);
    if (outermost == 0)
        return 0;
    int root = 0;
    for (int id = nodeId;; id = node(id).parent) {
        if (node(id).type == DomNode::Element && isPlain(id))
            root = id;
        if (id == outermost)
            return root;
    }
}

std::pair<int, int> SourceWriter::verbatimLines(int rootId, int nodeId) const
{
    const Verbatim written = writeVerbatim(rootId, nodeId);
    return {written.first, written.last};
}

// Whether everything in an element is text and ordinary elements: nothing to fold, nothing
// missing.
bool SourceWriter::isPlain(int nodeId) const
{
    QList<int> pending{nodeId};
    while (!pending.isEmpty()) {
        const DomNode &current = node(pending.takeLast());
        if (isText(current))
            continue;
        const bool ordinary = current.type == DomNode::Element && current.childrenKnown
                && (current.id == nodeId || !foldsAtFirst(current))
                && std::none_of(current.attached.cbegin(), current.attached.cend(),
                                [this](int id) { return isPageContent(node(id)); });
        if (!ordinary)
            return false;
        pending += current.children;
    }
    return true;
}

bool SourceWriter::isVerbatim(const DomNode &node, bool keepsSpace) const
{
    return (keepsSpace || keepsWhiteSpace(node)) && isPlain(node.id);
}

bool SourceWriter::isOneLine(const DomNode &found) const
{
    const QList<int> contents = contentsOf(found.id);
    return found.childrenKnown && std::all_of(contents.cbegin(), contents.cend(), [this](int id) {
               return isText(node(id));
           });
}

// The element a node belongs to, so that pointing at any row marks something on the page.
int SourceWriter::elementOf(int nodeId) const
{
    for (int id = nodeId; id != 0; id = node(id).parent) {
        if (node(id).type == DomNode::Element)
            return id;
    }
    return nodeId;
}

// Returns how many attributes are behind the fold in whole or in part, open or not.
int SourceWriter::addOpeningTag(QList<SourceSpan> &spans, const DomNode &node, int foldOwner) const
{
    addSpan(spans, SourceSpan::Tag, u'<' + tagName(node));
    if (node.link == DomNode::ShadowRoot) {
        addSpan(spans, SourceSpan::Attribute, " shadowrootmode=\""_L1 + node.shadowMode + u'"');
    }

    const bool open = isOpen(foldOwner, FoldKind::Attributes);
    int foldable = 0;
    int cut = 0;
    const QChar sign = open ? u'-' : u'+';
    for (const DomAttribute &attribute : node.attributes) {
        const SourceDraft *draft = draftOf(node.id, attribute.name);
        const SourceRemark *remark = remarkOn(node.id, attribute.name);
        // Then what the page has is shown.
        const bool isReplaced = remark && remark->kind == SourceRemark::Replaced;
        const bool shown = isShownAttribute(node, attribute.name);
        if (!shown)
            ++foldable;
        if (!shown && !open && !draft && !remark)
            continue;
        const qsizetype length = shownLength(node, attribute);
        const qsizetype rest = attribute.value.size() - length;
        const QString value = open ? attribute.value : attribute.value.first(length);
        const QString before = u' ' + attribute.name + "=\""_L1;
        if (draft || (remark && !isReplaced)) {
            addSpan(spans, SourceSpan::Attribute, before);
            spans.append(draft ? draftSpan(SourceSpan::Attribute, *draft)
                               : SourceSpan{.kind = SourceSpan::Attribute,
                                            .text = escapedAttribute(remark->text),
                                            .place = remark->place,
                                            .length = remark->text.size()});
            spans.last().wrong = remark && !isReplaced;
            addSpan(spans, SourceSpan::Attribute, u"\""_s);
            continue;
        }
        if (isEditableAttribute(attribute.name)) {
            addSpan(spans, SourceSpan::Attribute, before);
            spans.append({.kind = SourceSpan::Attribute,
                          .text = escapedAttribute(value),
                          .place = {node.id, attribute.name},
                          .length = attribute.value.size()});
        } else {
            addSpan(spans, SourceSpan::Attribute,
                    before + escapedAttribute(value) + (rest == 0 ? u"\""_s : QString()));
            if (rest == 0)
                continue;
        }
        if (rest > 0) {
            ++cut;
            addSpan(spans, SourceSpan::Fold, sign + u"%1 letters"_s.arg(rest));
        }
        addSpan(spans, SourceSpan::Attribute, u"\""_s);
    }
    if (foldable > 0) {
        addSpan(spans, SourceSpan::Tag, u" "_s);
        addSpan(spans, SourceSpan::Fold, sign + QString::number(foldable));
    }
    addSpan(spans, SourceSpan::Tag, u">"_s);
    return foldable + cut;
}

void SourceWriter::addAttributeFold(SourceRow &row, int foldOwner) const
{
    row.foldId = foldIdOf(foldOwner, FoldKind::Attributes);
    row.folded = !isOpen(foldOwner, FoldKind::Attributes);
}

// A part of a text as it is written in this place.
QString SourceWriter::written(const DomNode &text, const QString &part) const
{
    const DomNode *parent = m_tree.node(text.parent);
    return parent && holdsRawText(*parent) ? part : escapedText(part);
}

bool SourceWriter::isEditable(const DomNode &text) const
{
    return isEditableText(m_tree, text);
}

const SourceDraft *SourceWriter::draftOf(int nodeId, const QString &attribute) const
{
    const bool found = m_state.draft && m_state.draft->place.node == nodeId
            && m_state.draft->place.attribute == attribute;
    return found ? &*m_state.draft : nullptr;
}

const SourceRemark *SourceWriter::remarkOn(int nodeId, const QString &attribute) const
{
    const auto found = std::ranges::find_if(m_state.remarks, [&](const SourceRemark &remark) {
        return remark.place.node == nodeId && remark.place.attribute == attribute;
    });
    return found == m_state.remarks.cend() ? nullptr : &*found;
}

// The first thing to say about a piece of a row.
void SourceWriter::addRemark(SourceRow &row) const
{
    for (const SourceSpan &span : std::as_const(row.spans)) {
        const auto &[nodeId, attribute] = span.place;
        const SourceRemark *remark = nodeId ? remarkOn(nodeId, attribute) : nullptr;
        if (!remark)
            continue;
        if (remark->kind == SourceRemark::Replaced) {
            // Whoever types there doesn't see what the page has, so it can wait.
            if (draftOf(nodeId, attribute))
                continue;
            row.remark = u"The page changed this."_s;
            row.replaced = span.place;
            return;
        }
        const QString kept = keptThing(node(nodeId), attribute);
        if (remark->kind == SourceRemark::NoAddress) {
            row.remark = "This address doesn't work. "_L1 + kept;
        } else {
            const QString scheme = remark->text.trimmed().section(u':', 0, 0).toLower();
            row.remark = "Add a site after "_L1 + scheme + "://. "_L1 + kept;
        }
        return;
    }
}

// Whether somebody deleted all of a text. Its place stays, so that something can be written there
// again. Pages have empty texts of their own, which nobody needs to see.
bool SourceWriter::isEmptied(const DomNode &text) const
{
    return text.value.isEmpty() && isEditable(text)
            && (m_state.changed.contains(text.parent) || remarkOn(text.id));
}

// A text where white space doesn't count. What is around the words stays out of what can be
// edited.
void SourceWriter::addText(QList<SourceSpan> &spans, const DomNode &text) const
{
    if (const SourceDraft *draft = draftOf(text.id)) {
        addSpan(spans, SourceSpan::Text, withSingleSpaces(written(text, draft->before)));
        spans.append(draftSpan(SourceSpan::Text, *draft));
        addSpan(spans, SourceSpan::Text, withSingleSpaces(written(text, draft->after)));
        return;
    }
    if (isEmptied(text)) {
        spans.append({.place = {text.id, {}}});
        return;
    }
    const auto [start, length] = wordsIn(text.value);
    if (length == 0 || !isEditable(text)) {
        addSpan(spans, SourceSpan::Text, withSingleSpaces(written(text, text.value)));
        return;
    }
    if (start > 0)
        addSpan(spans, SourceSpan::Text, u" "_s);
    spans.append({.text = withSingleSpaces(written(text, text.value.sliced(start, length))),
                  .place = {text.id, {}},
                  .start = start,
                  .length = length});
    if (start + length < text.value.size())
        addSpan(spans, SourceSpan::Text, u" "_s);
}

// A text whose spaces and line breaks are part of the page.
void SourceWriter::writeLines(Verbatim &lines, const DomNode &text) const
{
    const bool editable = isEditable(text);
    const SourceDraft *draft = draftOf(text.id);
    const QString value = draft ? draft->before + draft->text + draft->after : text.value;
    lines.addLines(value, [&](const QString &line, qsizetype start) {
        if (draft && start == draft->before.size()) {
            lines.lines.last().append(draftSpan(SourceSpan::Text, *draft));
            return;
        }
        const QString shown = written(text, line);
        if (!editable || line.isEmpty())
            addSpan(lines.lines.last(), SourceSpan::Text, shown);
        else
            lines.lines.last().append(
                    {.text = shown, .place = {text.id, {}}, .start = start, .length = line.size()});
    });
}

SourceWriter::Verbatim SourceWriter::writeVerbatim(int rootId, int wantedId) const
{
    struct Task
    {
        int node;
        bool closing;
    };

    Verbatim written;
    QHash<int, int> changedStarts;
    QList<Task> tasks{{rootId, false}};
    while (!tasks.isEmpty()) {
        const Task task = tasks.takeLast();
        const DomNode &current = node(task.node);
        if (!task.closing && current.id != rootId && m_state.changed.contains(current.id))
            changedStarts.insert(current.id, written.current());
        if (!task.closing && current.id == wantedId)
            written.first = written.current();
        if (isText(current)) {
            writeLines(written, current);
        } else if (task.closing) {
            if (!isVoid(current) || !current.children.isEmpty())
                addSpan(written.lines.last(), SourceSpan::Tag, closingTag(current));
        } else {
            if (addOpeningTag(written.lines.last(), current, rootId) > 0)
                written.folds.insert(written.current());
            tasks.append({current.id, true});
            for (auto id = current.children.crbegin(); id != current.children.crend(); ++id)
                tasks.append({*id, false});
        }
        if (current.id == wantedId)
            written.last = written.current();
        if (task.closing && changedStarts.contains(current.id)) {
            for (int line = changedStarts.take(current.id); line <= written.current(); ++line)
                written.changed.insert(line);
        }
    }
    return written;
}

SourceRow SourceWriter::foldRow(const DomNode &node, int indent) const
{
    const bool open = isOpen(node.id, FoldKind::Contents);
    return {.node = node.id,
            .part = SourceRow::FoldLine,
            .element = node.type == DomNode::Comment ? node.id : elementOf(node.id),
            .indent = indent,
            .spans = {{SourceSpan::Fold, foldText(open, foldLabel(node))}},
            .foldId = foldIdOf(node.id, FoldKind::Contents),
            .folded = !open};
}

SourceRow SourceWriter::wrapperRow(const QList<int> &run, int indent) const
{
    QStringList names;
    for (const int id : run)
        names.append(node(id).name);
    const bool open = isOpen(run.first(), FoldKind::Wrapper);
    return {.node = run.first(),
            .part = SourceRow::FoldLine,
            .element = run.first(),
            .indent = indent,
            .spans = {{SourceSpan::Fold, foldText(open, wrapperLabel(names))}},
            .foldId = foldIdOf(run.first(), FoldKind::Wrapper),
            .folded = !open};
}

SourceRow SourceWriter::waitingRow(const DomNode &node, int indent) const
{
    return {.node = node.id,
            .part = SourceRow::Waiting,
            .element = elementOf(node.id),
            .indent = indent,
            .spans = {{SourceSpan::Fold, foldText(false, u"what is inside"_s)}},
            .foldId = foldIdOf(node.id, FoldKind::Missing),
            .folded = true};
}

SourceRow SourceWriter::closingRow(const DomNode &node, int indent) const
{
    return {.node = node.id,
            .part = SourceRow::Closing,
            .element = elementOf(node.id),
            .indent = indent,
            .spans = {{SourceSpan::Tag, closingTag(node)}}};
}

QList<SourceRow> SourceWriter::verbatimRows(const DomNode &node, int indent) const
{
    const Verbatim written = writeVerbatim(node.id, 0);
    QList<SourceRow> rows;
    rows.reserve(written.lines.size());
    std::optional<SourcePlace> told;
    for (int line = 0; line < written.lines.size(); ++line) {
        SourceRow row{.node = node.id,
                      .part = line == 0 ? SourceRow::Opening : SourceRow::Line,
                      .line = line,
                      .element = node.id,
                      .indent = indent,
                      .spans = written.lines.at(line),
                      .changed = written.changed.contains(line)
                              || (line == 0 && m_state.changed.contains(node.id))};
        addRemark(row);
        // Once is enough, also for a text with many lines.
        if (row.replaced && std::exchange(told, row.replaced) == row.replaced) {
            row.remark.clear();
            row.replaced.reset();
        }
        if (written.folds.contains(line))
            addAttributeFold(row, node.id);
        rows.append(row);
    }
    return rows;
}

QList<SourceRow> SourceWriter::textRows(const DomNode &node, int indent, bool keepsSpace) const
{
    if (!keepsSpace && isHidden(node.id))
        return {};
    Verbatim lines;
    if (keepsSpace)
        writeLines(lines, node);
    else
        addText(lines.lines.last(), node);
    QList<SourceRow> rows;
    for (int line = 0; line < lines.lines.size(); ++line) {
        rows.append({.node = node.id,
                     .part = SourceRow::Line,
                     .line = line,
                     .element = elementOf(node.id),
                     .indent = indent,
                     .spans = lines.lines.at(line)});
        if (line == 0)
            addRemark(rows.last());
    }
    return rows;
}

QList<SourceRow> SourceWriter::commentRows(const DomNode &node, int indent) const
{
    Verbatim written;
    addSpan(written.lines.last(), SourceSpan::Tag, u"<!--"_s);
    written.addLines(node.value, [&](const QString &line, qsizetype) {
        addSpan(written.lines.last(), SourceSpan::Text, line);
    });
    addSpan(written.lines.last(), SourceSpan::Tag, u"-->"_s);

    QList<SourceRow> rows;
    for (int line = 0; line < written.lines.size(); ++line) {
        rows.append({.node = node.id,
                     .part = SourceRow::Line,
                     .line = line,
                     .element = node.id,
                     .indent = indent,
                     .spans = written.lines.at(line)});
    }
    return rows;
}

} // namespace wakaba
