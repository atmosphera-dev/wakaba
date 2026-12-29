// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>

namespace wakaba {

// Keep the same surface across a response, including a window that outlives its popup.
struct QuickDialogSurface
{
    QPointer<QObject> popup;
    QPointer<QQuickItem> content;
    QPointer<QQuickWindow> window;
    QPointer<QQuickWindow> owner;
    bool captured = false;
    bool separateWindow = false;

    static QuickDialogSurface capture(QObject *popup, QQuickWindow *owner)
    {
        auto *content = popup ? popup->property("contentItem").value<QQuickItem *>() : nullptr;
        auto *window = content ? content->window() : nullptr;
        return {popup, content, window, owner, popup && content && window && owner,
                window && window != owner};
    }

    bool shown() const
    {
        return captured && popup && content && window && owner
                && popup->property("visible").toBool() && popup->property("opened").toBool()
                && content->isVisible() && content->width() > 0 && content->height() > 0
                && content->window() == window && window->isVisible() && window->isExposed();
    }

    bool retired() const
    {
        return captured && (!popup || (!popup->property("visible").toBool()
                                      && !popup->property("opened").toBool()))
                && (!content || !content->isVisible())
                && (!separateWindow || !window || !window->isVisible());
    }

    static QuickDialogSurface find(QQuickWindow *owner, const char *implementation)
    {
        QuickDialogSurface found;
        if (!owner)
            return found;
        // Qt reparents the fallback implementation to its owning QQuickWindow on show.
        // Do not mistake a wrapper, unrelated Popup, or another owner's chooser for it.
        for (QObject *object : owner->children()) {
            if (!object->inherits(implementation))
                continue;
            const auto candidate = capture(object, owner);
            if (!candidate.shown())
                continue;
            if (found.captured)
                return {}; // Ambiguous: never silently observe the wrong chooser.
            found = candidate;
        }
        return found;
    }
};

} // namespace wakaba
