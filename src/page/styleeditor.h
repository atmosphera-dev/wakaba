// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "stylerows.h"

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

#include <optional>
#include <functional>

namespace wakaba {

class ProtocolClient;
struct ProtocolReply;

struct StyleChange
{
    QString property;
    QString value;
    // What was shown before the first change.
    StyleValue previous;
    // The page tells this value in other words than it was written in.
    bool inOtherWords = false;

    bool operator==(const StyleChange &) const = default;
};

// Changes the inline styles of elements, and takes changes back exactly.
//
// Remembers what each element should have. One request is under way at a time; when it ends,
// the newest wish is sent, so values passed in between are skipped and the last one arrives.
//
// Elements are named by their DevTools backend id, which stays the same when node ids expire.
class StyleEditor : public QObject
{
    Q_OBJECT

public:
    using RemoveEmptyStyle =
            std::function<void(int nodeId, const QObject *context, std::function<void(bool)> done)>;
    StyleEditor(ProtocolClient *client, RemoveEmptyStyle removeEmptyStyle, QObject *parent = nullptr);

    // Makes an element known by its current node id. Needed before changing it.
    void setNode(int element, int nodeId, bool hasStyleAttribute);

    void change(int element, const StyleChange &change);
    void undo(int element, const QString &property);

    // The wished changes. One that the page refused is not among them any more.
    QList<StyleChange> changes(int element) const { return m_elements.value(element).wanted; }
    bool isSettled(int element) const;
    // Whether the page has accepted a change to the element with this node id.
    bool isChanged(int nodeId) const;

    // Asks for the present node ids of the changed elements, after expireNodeIds().
    void renewNodeIds();
    void expireNodeIds();
    // For a new page.
    void clear();

    void onDomEvent(const QString &method, const QJsonObject &params);

signals:
    // Everything wished for the element was answered.
    void settled(int element);
    // The page got the first change to this element, or the last one was undone. Told again
    // for each changed element when it gets a new node id.
    void nodeChanged(int nodeId, bool changed);

private:
    // The style attribute as the page has it now.
    struct InlineText
    {
        QString text;
        QString styleSheetId;
        QJsonObject range;
    };

    struct Element
    {
        int nodeId = 0;
        bool hasStyleAttribute = false;

        // Before our first change.
        QString original;
        bool originalHadAttribute = false;

        QList<StyleChange> wanted;
        QList<StyleChange> accepted;
        // The text of the accepted changes.
        QString written;
        // Whether it was ever changed. Then a change can come back.
        bool touched = false;
        // What nodeChanged() said last about the present node id.
        bool reported = false;
        // Missing when it has to be read (again).
        std::optional<InlineText> current;
    };

    struct UnderWay
    {
        int element = 0;
        QString text = {};
        QList<StyleChange> changes = {};
        bool usesKnownText = false;
        bool pageInterfered = false;
    };

    static std::optional<InlineText> readInlineText(const QJsonObject &style);
    static QString textWith(const Element &element, const QList<StyleChange> &changes);

    static void adoptNodeId(Element &element, int nodeId);
    void report(int element);
    void wishChanged(int element);
    void sendNext();
    void readText(int element);
    void onTextRead(int element, const ProtocolReply &reply);
    void writeText(int element, bool usesKnownText);
    void onTextWritten(const ProtocolReply &reply);
    void refuse(int element);
    void finish(int element);
    int elementOf(int nodeId) const;

    ProtocolClient *m_client;
    RemoveEmptyStyle m_removeEmptyStyle;
    QHash<int, Element> m_elements;
    std::optional<UnderWay> m_underWay;
};

} // namespace wakaba
