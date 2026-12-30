// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QList>
#include <QObject>
#include <QString>

#include <functional>

namespace wakaba {

// What the kid changed in the page, step by step, so that it can be taken back in that order.
// It is the same row of steps for texts, attributes and styles.
class EditSteps : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY canUndoChanged)

public:
    // Gives a place back the value it had before a step. A null text is what the page itself
    // has there; an empty one is a value like any other.
    using Restore = std::function<void(const QString &before)>;

    // Says whether an element is still in the page.
    explicit EditSteps(std::function<bool(int element)> isThere, QObject *parent = nullptr);

    // A place in an element got another value. As long as nothing else is changed and nobody
    // calls endStep(), all changes of one place are one step, so a word is not taken back
    // letter by letter. Back to how the step began, there is no step.
    // Returns whether a new step began with this.
    bool changed(int element, const QString &place, const QString &before, const QString &after,
                 Restore restore);
    void endStep() { m_open = false; }

    // Whether there is a step in an element that is still there.
    bool canUndo() const;
    // Takes the last step back. Steps in elements that the page has replaced are left out.
    void undo();
    // For a new page.
    void clear();
    // Elements came or went.
    void lookAgain();

signals:
    void canUndoChanged();

private:
    struct Step
    {
        int element = 0;
        QString place;
        QString before;
        Restore restore;
    };

    const std::function<bool(int element)> m_isThere;
    QList<Step> m_steps;
    // Whether the next change can still belong to the last step.
    bool m_open = false;
    bool m_couldUndo = false;
};

} // namespace wakaba
