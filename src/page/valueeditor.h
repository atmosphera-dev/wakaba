// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "sourcelines.h"

#include <QHash>
#include <QObject>
#include <QString>

#include <optional>

namespace wakaba {

class DomTree;
class EditSteps;
class PageInspector;

// Changes texts and the values of attributes in the page, and takes changes back exactly. The
// style attribute isn't for this; see StyleEditor.
//
// Remembers what each place should have. One request is under way at a time; when it ends, the
// newest wish is sent, so values passed in between are skipped and the last one arrives.
//
// Nodes are remembered by their backend id, which stays the same when node ids expire.
class ValueEditor : public QObject
{
    Q_OBJECT

public:
    // All three must outlive this object. The tree has to hear of changes before.
    ValueEditor(PageInspector *inspector, const DomTree *tree, EditSteps *steps,
                QObject *parent = nullptr);

    // Does nothing for a place that isn't there.
    void change(const SourcePlace &place, const QString &value);
    // Gives a place back what the page had there. This is a step as well.
    void undo(const SourcePlace &place);
    // Puts back what somebody typed and the page has replaced since. It happens once: when the
    // page replaces it again, it is only told again.
    void putBack(const SourcePlace &place);

    // What the place has, or will have once the page has answered.
    std::optional<QString> value(const SourcePlace &place) const;
    // Whether the page has answered to every change.
    bool isSettled() const;
    // Whether something in this element is not as the page had it.
    bool isChanged(int elementId) const;

    // For a new page.
    void clear();

signals:
    // The first change in an element, or the last one was taken back. After the document was
    // read again, the changed elements are told again with their new node ids.
    void elementChanged(int elementId);
    // There is something to say about a place, or not any more.
    void remarked(const wakaba::SourcePlace &place,
                  const std::optional<wakaba::SourceRemark> &remark);
    // See isSettled().
    void settled();

private:
    struct Place
    {
        // A backend id.
        int node = 0;
        QString attribute;

        bool operator==(const Place &) const = default;
        friend size_t qHash(const Place &place, size_t seed = 0)
        {
            return qHashMulti(seed, place.node, place.attribute);
        }
    };
    struct Value
    {
        // What the page had there by itself the last time.
        QString original;
        QString wanted;
        // What the page has now.
        QString present;
        // What the page had when somebody began to type here. While an address makes no sense,
        // the page has this.
        QString kept;
        // What was sent last.
        QString written = {};
        // Whether the wish still has to be sent.
        bool wished = false;
        // What there is to say about it.
        std::optional<SourceRemark::Kind> remark = {};
        // What was typed there before the page replaced it.
        QString replaced = {};
    };

    std::optional<Place> placeOf(const SourcePlace &place) const;
    std::optional<QString> valueIn(const Place &place) const;
    int elementOf(const Place &place) const;
    Value &remember(const Place &place, const QString &present);
    void set(const Place &place, const QString &value);
    void restore(const Place &place, const QString &before);
    void lookAt(int nodeId);
    void lookAtAll();
    void look(const Place &place);
    void forgetIfUnchanged(const Place &place);
    void sendNext();
    void send(const Place &place, const QString &value);
    void onAnswer(bool ok);
    void onAddressChecked(const QString &address, bool makesSense);
    void setRemark(const Place &place, std::optional<SourceRemark::Kind> kind);
    void tellRemark(const Place &place);

    PageInspector *m_inspector;
    const DomTree *m_tree;
    EditSteps *m_steps;
    // Places that were never changed, or have again what they had, are not in here.
    QHash<Place, Value> m_values;
    std::optional<Place> m_underWay;
};

} // namespace wakaba
