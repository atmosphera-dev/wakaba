// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "include/internal/cef_types_wrappers.h"

#include <QCursor>
#include <QEvent>
#include <QList>
#include <QPointF>
#include <QString>

#include <chrono>
#include <optional>
#include <vector>

class QInputMethodEvent;
class QKeyEvent;
class QWheelEvent;

// Translates Qt's input events for the engine, and the engine's cursors for Qt.
namespace wakaba {

uint32_t eventFlags(Qt::KeyboardModifiers modifiers, Qt::MouseButtons buttons);

CefMouseEvent mouseEvent(const QPointF &position, Qt::KeyboardModifiers modifiers,
                         Qt::MouseButtons buttons);

// Pages only know three buttons.
std::optional<cef_mouse_button_type_t> mouseButton(Qt::MouseButton button);

struct WheelStep
{
    CefMouseEvent event;
    QPoint delta;
};
// Nothing when the event only says that a touchpad gesture begins or ends.
std::optional<WheelStep> wheelStep(const QWheelEvent &event);

int windowsKeyCode(const QKeyEvent &event);

struct KeyInput
{
    std::vector<CefKeyEvent> events;
    // Text one key event can't carry, to be entered after the events.
    QString text;
};
KeyInput keyInput(const QKeyEvent &event);

struct Composition
{
    // Text to enter for good.
    QString commit;
    int replacementStart = 0;
    int replacementLength = 0;
    // Text still being composed.
    QString preedit;
    std::vector<CefCompositionUnderline> underlines;
    CefRange selection;
};
Composition composition(const QInputMethodEvent &event);
struct InputMethodEdits
{
    // When disjoint, remove the selection/preedit before applying replacement.
    CefRange removal = CefRange::InvalidRange();
    CefRange replacement = CefRange::InvalidRange();
    // Where the next preedit starts, after the commit. Also collapses CEF's preserved selection.
    CefRange cursor = CefRange::InvalidRange();
};
// Qt offsets address committed text after removing selection, ignoring old preedit.
// No plan when an explicit replacement has no known base; ordinary input uses CEF's caret.
std::optional<InputMethodEdits> inputMethodEdits(const Composition &input,
                                                 const CefRange &selection,
                                                 const CefRange &preedit = CefRange::InvalidRange(),
                                                  bool composing = false);

struct ReadyInputMethod
{
    Composition input;
    InputMethodEdits edits;
};

// Preserve whole events, in order, until the renderer supplies their replacement base.
class PendingInputMethods
{
public:
    void append(Composition input);
    std::optional<ReadyInputMethod> take(const CefRange &selection, const CefRange &preedit,
                                         bool composing);
    bool isEmpty() const { return m_inputs.isEmpty(); }
    void dropFirst();
    void clear();

private:
    QList<Composition> m_inputs;
};

Qt::CursorShape cursorShape(cef_cursor_type_t type);
QCursor cursor(cef_cursor_type_t type, const CefCursorInfo &custom);

// Tells single, double and triple clicks apart.
class ClickCounter
{
public:
    ClickCounter(std::chrono::milliseconds interval, int distance);

    // The number of the click that this press starts, from 1 to 3.
    int press(Qt::MouseButton button, const QPointF &position, std::chrono::milliseconds time);
    // The number of the click that is going on.
    int current() const;

private:
    std::chrono::milliseconds m_interval;
    int m_distance;
    Qt::MouseButton m_button = Qt::NoButton;
    QPointF m_position;
    std::chrono::milliseconds m_time{};
    int m_count = 0;
};

} // namespace wakaba
