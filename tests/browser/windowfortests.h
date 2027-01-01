// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "browserfortests.h"
#include "../quickdialogsurface.h"

#include "livepage.h"
#include "pageview.h"
#include "protocoltransport.h"
#include "sourcemodel.h"
#include "sourcetext.h"

#include <QJsonDocument>
#include <QJsonObject>

#include <functional>

// The window of the program with a page, its questions and its menu.
namespace wakaba {

using namespace Qt::StringLiterals;

// Surface-retirement regressions observe Qt Quick's in-process dialog, not a portal.
class ScopedQuickDialogs
{
public:
    ScopedQuickDialogs() : m_wasSet(QCoreApplication::testAttribute(Qt::AA_DontUseNativeDialogs))
    {
        QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
    }
    ~ScopedQuickDialogs() { QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, m_wasSet); }

    Q_DISABLE_COPY_MOVE(ScopedQuickDialogs)

private:
    bool m_wasSet;
};

inline QQuickItem *findItem(QQuickItem *item, const std::function<bool(QQuickItem *)> &matches)
{
    if (!item->isVisible())
        return nullptr;
    if (matches(item))
        return item;
    for (QQuickItem *child : item->childItems()) {
        if (QQuickItem *found = findItem(child, matches))
            return found;
    }
    return nullptr;
}

// Something that isn't an item, like a dialog. What belongs to a tab is only a child of the
// items there, and not of the window.
inline QObject *findObject(const QQuickItem *item, const QString &name)
{
    if (auto *found = item->findChild<QObject *>(name))
        return found;
    for (const QQuickItem *child : item->childItems()) {
        if (QObject *found = findObject(child, name))
            return found;
    }
    return nullptr;
}

// Runs a script in the page as if the user had clicked there.
inline void run(const PageView *view, const QString &script)
{
    // DevTools takes each number only once.
    static int number = 1900000000;
    const QJsonObject message{
            {u"id"_s, ++number},
            {u"method"_s, u"Runtime.evaluate"_s},
            {u"params"_s, QJsonObject{{u"expression"_s, script}, {u"userGesture"_s, true}}}};
    view->transport()->send(QJsonDocument(message).toJson(QJsonDocument::Compact));
}

// Runs a script once the page was drawn. Until then the engine drops clicks, also while the
// window still shows the last page.
inline void runWhenDrawn(const PageView *view, const QString &script)
{
    run(view, u"requestAnimationFrame(() => requestAnimationFrame(() => { %1 }))"_s.arg(script));
}

// As "Hide the source" and "Show the source" in the menu do it.
inline bool turnSource(QQuickWindow *window, const char *method)
{
    QQuickItem *view = findItem(window->contentItem(), [](QQuickItem *item) {
        return item->metaObject()->indexOfMethod("closeSource(int)") >= 0;
    });
    return view && QMetaObject::invokeMethod(view, method, Q_ARG(int, int(Qt::OtherFocusReason)));
}
inline bool closeSource(QQuickWindow *window)
{
    return turnSource(window, "closeSource");
}
inline bool openSource(QQuickWindow *window)
{
    return turnSource(window, "openSource");
}

class Window : public Browser
{
public:
    Window(Engine &engine, const QUrl &address, const QSize &size = {1200, 700},
           const QUrl &file = {})
        : Browser(engine, address, size, file)
    {
        view = window->property(file.isEmpty() ? "view" : "second").value<PageView *>();
        if (!view)
            qFatal("The window has no page");
    }

    // One that is open already, and belongs to somebody else.
    explicit Window(QQuickWindow *open)
        : Browser(open), view(open->property("view").value<PageView *>())
    {
    }

    PageDialogs *dialogs() const { return view->dialogs(); }
    LivePage *live() const { return window->property("livePage").value<LivePage *>(); }
    SourceModel *source() const
    {
        return live() ? qobject_cast<SourceModel *>(live()->sourceModel()) : nullptr;
    }
    QString pointedText() const
    {
        const int row = source() ? source()->firstRow(live()->pointedNode()) : -1;
        return row < 0 ? QString() : sourceText({source()->rows().value(row)}).trimmed();
    }

    QQuickItem *itemWith(const char *property, const QVariant &value) const
    {
        const auto matches = [&](QQuickItem *item) { return item->property(property) == value; };
        QQuickItem *found = findItem(window->contentItem(), matches);
        // Menus lie over the window's contents.
        QQuickItem *overlay = window->contentItem()->parentItem();
        return found || !overlay ? found : findItem(overlay, matches);
    }
    QObject *object(const QString &name) const { return findObject(window->contentItem(), name); }
    static QQuickItem *buttonIn(QQuickItem *where, const QString &text)
    {
        return findItem(where, [&](QQuickItem *item) {
            return item->property("text") == text && item->inherits("QQuickAbstractButton");
        });
    }
    QQuickItem *button(const QString &text) const { return buttonIn(window->contentItem(), text); }
    // A place of the bar. Guest and No profile share a tile, which shows the other one of them as
    // long as Alt is held.
    bool choosePlace(const QString &name) const
    {
        const bool isOther = !button(name);
        if (isOther)
            QTest::keyPress(window, Qt::Key_Alt);
        const QQuickItem *tile = button(name);
        if (tile)
            click(tile);
        if (isOther)
            QTest::keyRelease(window, Qt::Key_Alt);
        return tile;
    }
    // An answer in the question that is shown; elsewhere there may be a button with the same
    // text. Only once an answer is taken at all, which is late when the window draws slowly.
    bool press(const QString &text) const
    {
        QQuickItem *answer = nullptr;
        const auto isReady = [&] {
            QQuickItem *question = itemWith("ready", true);
            answer = question ? buttonIn(question, text) : nullptr;
            return answer != nullptr;
        };
        if (!QTest::qWaitFor(isReady, patience))
            return false;
        click(answer);
        return true;
    }
    void click(const QQuickItem *item) const
    {
        QTest::mouseClick(window, Qt::LeftButton, {},
                          item->mapToScene(item->boundingRect().center()).toPoint());
    }
    // A place in the page, as a place in the window.
    QPoint place(int x, int y) const { return view->mapToScene(QPointF(x, y)).toPoint(); }
    void moveOnPage(int x, int y) const
    {
        QTest::mouseMove(window, place(x, y));
        QTest::mouseMove(window, place(x, y) + QPoint(1, 0));
    }
    bool openMenu(int x, int y) const
    {
        moveOnPage(x, y);
        QTest::mouseClick(window, Qt::RightButton, {}, place(x, y));
        if (!QTest::qWaitFor([&] { return view->target()->isActive() && menuEntry(u"Reload"_s); }))
            return false;
        // The entries get their places when they are drawn.
        window->grabWindow();
        return true;
    }
    QQuickItem *menuEntry(const QString &text) const { return entryIn(u"pageMenu"_s, text); }
    // Opens the list in the page menu, and finds a place there.
    QQuickItem *placeEntry(const QString &list, const QString &name) const
    {
        const QQuickItem *entry = menuEntry(list);
        if (!entry)
            return nullptr;
        click(entry);
        if (!QTest::qWaitFor([&] { return entryIn(u"placesMenu"_s, name); }))
            return nullptr;
        window->grabWindow();
        return entryIn(u"placesMenu"_s, name);
    }
    QQuickItem *entryIn(const QString &name, const QString &text) const
    {
        QObject *menu = window->findChild<QObject *>(name);
        if (!menu || !menu->property("opened").toBool())
            return nullptr;
        auto *content = menu->property("contentItem").value<QQuickItem *>();
        return findItem(content, [&](QQuickItem *item) {
            return item->property("text") == text && item->property("glyph").isValid();
        });
    }
    bool choose(const QString &text) const
    {
        const QQuickItem *entry = menuEntry(text);
        if (!entry || !entry->isEnabled())
            return false;
        click(entry);
        return QTest::qWaitFor([&] { return !view->target()->isActive(); });
    }

    PageView *view = nullptr;
};

} // namespace wakaba
