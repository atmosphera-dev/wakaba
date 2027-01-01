// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "programfortests.h"

#include "stylemodel.h"

#include <QAbstractItemModel>
#include <QSet>

namespace wakaba {

// The piece of the source where the words of an element are, as the model tells it.
inline QVariant wordsOf(const SourceModel &source, int node)
{
    for (int row = std::max(0, source.firstRow(node)); row < source.rowCount(); ++row) {
        const auto spans = source.index(row, 0).data(SourceModel::SpansRole).toList();
        for (const QVariant &span : spans) {
            const QVariantMap piece = span.toMap();
            if (piece.contains(u"node"_s) && piece.value(u"attribute"_s).toString().isEmpty()
                && !piece.value(u"text"_s).toString().trimmed().isEmpty())
                return span;
        }
    }
    return {};
}

// Does with a page what leaves something of it in the window: points at the link at 40, 95,
// changes its text and its style, asks for a download, starts to type an address and opens
// the menu. All words for that are from the page. Says what was not possible, or nothing.
inline QString usePage(const BrowserWindow *opened)
{
    const Window shown(opened->window());
    const QString words = shown.view->title();
    if (!Program::use(opened))
        return u"window"_s;
    const auto pointed = [&] {
        shown.moveOnPage(40, 95);
        return shown.live() && shown.live()->pointedNode() != 0 && shown.source()
                && wordsOf(*shown.source(), shown.live()->pointedNode()).isValid();
    };
    if (!waitFor(pointed))
        return u"pointing"_s;

    auto *styles = qobject_cast<StyleModel *>(shown.live()->stylesModel());
    if (!styles || !waitFor([&] { return styles->rowCount() > 0; }))
        return u"styles"_s;
    styles->startLine();
    styles->edit(u"font-family: "_s + words);
    styles->endEdit();

    QQuickItem *editor = findItem(opened->window()->contentItem(), [](QQuickItem *item) {
        return item->metaObject()->indexOfMethod("begin(QVariant)") >= 0
                && item->property("attribute").isValid();
    });
    if (!editor)
        return u"editor"_s;
    // Not only whether there is something to undo: that is so after the change of the style, too.
    const int node = shown.live()->pointedNode();
    bool hasBegun = false;
    QMetaObject::invokeMethod(editor, "begin", Q_RETURN_ARG(bool, hasBegun),
                              Q_ARG(QVariant, wordsOf(*shown.source(), node)));
    const QString typed = editor->property("text").toString() + u'x';
    QTest::keyClick(opened->window(), 'x');
    if (!hasBegun || editor->property("text") != typed)
        return u"typing in the source"_s;
    QTest::keyClick(opened->window(), Qt::Key_Return);
    const auto isChanged = [&] {
        return wordsOf(*shown.source(), node).toMap().value(u"text"_s).toString().contains(typed);
    };
    if (!waitFor(isChanged))
        return u"editing"_s;

    run(shown.view,
        u"{ const a = document.createElement('a'); a.download = document.title;"
        "a.href = URL.createObjectURL(new Blob(['x'])); a.click() }"_s);
    const auto isOffered = [&] {
        return findItem(opened->window()->contentItem(), [&](QQuickItem *item) {
            return item->property("fileName").toString().startsWith(words);
        });
    };
    if (!waitFor(isOffered))
        return u"download"_s;

    QTest::keyClick(opened->window(), Qt::Key_L, Qt::ControlModifier);
    for (const QChar letter : words)
        QTest::keyClick(opened->window(), letter.toLatin1());
    if (!shown.itemWith("edited", true))
        return u"typing"_s;
    return shown.openMenu(40, 95) ? QString() : u"menu"_s;
}

// Everything in the windows that has this text in one of its properties, or in a model.
class Holders
{
public:
    explicit Holders(const QString &text) : m_text(text) { }

    QStringList in(const BrowserWindows &windows)
    {
        m_seen.clear();
        m_found.clear();
        look(&windows, u"windows"_s);
        for (const BrowserWindow *window : windows.windows())
            look(window->window(), u"window"_s);
        return m_found;
    }

private:
    void look(const QObject *object, const QString &where)
    {
        if (!object || m_seen.contains(object))
            return;
        m_seen.insert(object);
        const QString here = where + u'/' + QString::fromLatin1(object->metaObject()->className());
        const QMetaObject *meta = object->metaObject();
        for (int i = 0; i < meta->propertyCount(); ++i) {
            const QMetaProperty property = meta->property(i);
            if (property.isReadable())
                look(property.read(object), here + u'.' + QString::fromLatin1(property.name()));
        }
        if (const auto *model = qobject_cast<const QAbstractItemModel *>(object)) {
            const auto roles = model->roleNames();
            for (int row = 0; row < model->rowCount(); ++row) {
                for (auto role = roles.cbegin(); role != roles.cend(); ++role)
                    look(model->index(row, 0).data(role.key()),
                         here + u"[]."_s + QString::fromLatin1(*role));
            }
        }
        if (const auto *item = qobject_cast<const QQuickItem *>(object)) {
            for (const QQuickItem *child : item->childItems())
                look(child, where);
        }
        for (const QObject *child : object->children())
            look(child, where);
    }
    void look(QVariant value, const QString &where)
    {
        if (value.metaType() == QMetaType::fromType<QJSValue>())
            value = value.value<QJSValue>().toVariant();
        if (value.metaType().flags() & QMetaType::PointerToQObject) {
            look(value.value<QObject *>(), where);
        } else if (value.typeId() == QMetaType::QVariantList) {
            const auto list = value.toList();
            for (const QVariant &each : list)
                look(each, where);
        } else if (value.typeId() == QMetaType::QVariantMap) {
            const auto map = value.toMap();
            for (const QVariant &each : map)
                look(each, where);
        } else if (value.canConvert<QString>()
                   && value.toString().contains(m_text, Qt::CaseInsensitive)) {
            m_found << where;
        }
    }

    const QString m_text;
    QSet<const QObject *> m_seen;
    QStringList m_found;
};

} // namespace wakaba
