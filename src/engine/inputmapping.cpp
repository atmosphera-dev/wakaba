// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "inputmapping.h"

#include <climits>

#include "platform.h"

#include <QImage>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QPixmap>
#include <QTextCharFormat>
#include <QWheelEvent>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace wakaba {

namespace {

// Keys that have a name instead of a character.
constexpr auto namedKeys = std::to_array<std::pair<Qt::Key, int>>({
        {Qt::Key_Backspace, 0x08},  {Qt::Key_Tab, 0x09},     {Qt::Key_Backtab, 0x09},
        {Qt::Key_Clear, 0x0c},      {Qt::Key_Return, 0x0d},  {Qt::Key_Enter, 0x0d},
        {Qt::Key_Shift, 0x10},      {Qt::Key_Control, 0x11}, {Qt::Key_Alt, 0x12},
        {Qt::Key_AltGr, 0x12},      {Qt::Key_Pause, 0x13},   {Qt::Key_CapsLock, 0x14},
        {Qt::Key_Escape, 0x1b},     {Qt::Key_Space, 0x20},   {Qt::Key_PageUp, 0x21},
        {Qt::Key_PageDown, 0x22},   {Qt::Key_End, 0x23},     {Qt::Key_Home, 0x24},
        {Qt::Key_Left, 0x25},       {Qt::Key_Up, 0x26},      {Qt::Key_Right, 0x27},
        {Qt::Key_Down, 0x28},       {Qt::Key_Print, 0x2c},   {Qt::Key_Insert, 0x2d},
        {Qt::Key_Delete, 0x2e},     {Qt::Key_Meta, 0x5b},    {Qt::Key_Super_L, 0x5b},
        {Qt::Key_Super_R, 0x5c},    {Qt::Key_Menu, 0x5d},    {Qt::Key_NumLock, 0x90},
        {Qt::Key_ScrollLock, 0x91},
});

std::optional<int> namedKeyCode(int key)
{
    if (key >= Qt::Key_F1 && key <= Qt::Key_F24)
        return 0x70 + (key - Qt::Key_F1);
    const auto named = std::find_if(namedKeys.begin(), namedKeys.end(),
                                    [=](const auto &entry) { return entry.first == key; });
    return named == namedKeys.end() ? std::nullopt : std::optional(named->second);
}

std::optional<int> keypadKeyCode(int key)
{
    if (key >= Qt::Key_0 && key <= Qt::Key_9)
        return 0x60 + (key - Qt::Key_0);
    switch (key) {
    case Qt::Key_Asterisk:
        return 0x6a;
    case Qt::Key_Plus:
        return 0x6b;
    case Qt::Key_Minus:
        return 0x6d;
    case Qt::Key_Period:
    case Qt::Key_Comma:
        return 0x6e;
    case Qt::Key_Slash:
        return 0x6f;
    default:
        return std::nullopt;
    }
}

bool isLetterOrDigitKey(int key)
{
    return (key >= Qt::Key_A && key <= Qt::Key_Z) || (key >= Qt::Key_0 && key <= Qt::Key_9);
}

uint32_t keyFlags(const QKeyEvent &event)
{
    uint32_t flags = eventFlags(event.modifiers(), Qt::NoButton);
    if (event.modifiers() & Qt::KeypadModifier)
        flags |= EVENTFLAG_IS_KEY_PAD;
    if (event.isAutoRepeat())
        flags |= EVENTFLAG_IS_REPEAT;
    switch (platform::keySide(event.nativeScanCode())) {
    case platform::KeySide::Left:
        return flags | EVENTFLAG_IS_LEFT;
    case platform::KeySide::Right:
        return flags | EVENTFLAG_IS_RIGHT;
    case platform::KeySide::None:
        break;
    }
    return flags;
}

// What pressing the key types. Shortcuts and keys like Backspace type nothing,
// although Qt gives them a control character.
QString typedText(const QKeyEvent &event)
{
    if (event.modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
        return {};
    if (event.key() == Qt::Key_Return || event.key() == Qt::Key_Enter)
        return QStringLiteral("\r");
    const QString text = event.text();
    const bool printable = !text.isEmpty() && std::none_of(text.begin(), text.end(), [](QChar c) {
        return c.category() == QChar::Other_Control;
    });
    return printable ? text : QString();
}

cef_color_t opaqueColor(const QBrush &brush, cef_color_t otherwise)
{
    return brush.style() == Qt::NoBrush ? otherwise : brush.color().rgba();
}

CefCompositionUnderline underline(int start, int length, const QTextCharFormat &format)
{
    CefCompositionUnderline line;
    line.range = CefRange(start, start + length);
    line.color = opaqueColor(format.foreground(), 0xff000000);
    line.background_color = opaqueColor(format.background(), 0);
    // Input methods give the part being converted a background.
    line.thick = format.background().style() != Qt::NoBrush;
    line.style = CEF_CUS_SOLID;
    return line;
}

} // namespace

uint32_t eventFlags(Qt::KeyboardModifiers modifiers, Qt::MouseButtons buttons)
{
    uint32_t flags = EVENTFLAG_NONE;
    if (modifiers & Qt::ShiftModifier)
        flags |= EVENTFLAG_SHIFT_DOWN;
    if (modifiers & Qt::ControlModifier)
        flags |= EVENTFLAG_CONTROL_DOWN;
    if (modifiers & Qt::AltModifier)
        flags |= EVENTFLAG_ALT_DOWN;
    if (modifiers & Qt::MetaModifier)
        flags |= EVENTFLAG_COMMAND_DOWN;
    if (modifiers & Qt::GroupSwitchModifier)
        flags |= EVENTFLAG_ALTGR_DOWN;
    if (buttons & Qt::LeftButton)
        flags |= EVENTFLAG_LEFT_MOUSE_BUTTON;
    if (buttons & Qt::MiddleButton)
        flags |= EVENTFLAG_MIDDLE_MOUSE_BUTTON;
    if (buttons & Qt::RightButton)
        flags |= EVENTFLAG_RIGHT_MOUSE_BUTTON;
    return flags;
}

CefMouseEvent mouseEvent(const QPointF &position, Qt::KeyboardModifiers modifiers,
                         Qt::MouseButtons buttons)
{
    CefMouseEvent event;
    event.x = int(std::floor(position.x()));
    event.y = int(std::floor(position.y()));
    event.modifiers = eventFlags(modifiers, buttons);
    return event;
}

std::optional<cef_mouse_button_type_t> mouseButton(Qt::MouseButton button)
{
    switch (button) {
    case Qt::LeftButton:
        return MBT_LEFT;
    case Qt::MiddleButton:
        return MBT_MIDDLE;
    case Qt::RightButton:
        return MBT_RIGHT;
    default:
        return std::nullopt;
    }
}

std::optional<WheelStep> wheelStep(const QWheelEvent &event)
{
    // Only touchpads report pixels; they are used as they are. For wheels, one
    // notch is 120 in Qt and moves a page by 120 pixels.
    const bool precise = !event.pixelDelta().isNull();
    const QPoint delta = precise ? event.pixelDelta() : event.angleDelta();
    if (delta.isNull())
        return std::nullopt;
    CefMouseEvent mouse = mouseEvent(event.position(), event.modifiers(), event.buttons());
    if (precise)
        mouse.modifiers |= EVENTFLAG_PRECISION_SCROLLING_DELTA;
    return WheelStep{mouse, delta};
}

int windowsKeyCode(const QKeyEvent &event)
{
    if (const auto code = namedKeyCode(event.key()))
        return *code;
    if (event.modifiers() & Qt::KeypadModifier) {
        if (const auto code = keypadKeyCode(event.key()))
            return *code;
    }
    // Letters follow the layout, so shortcuts are where the user expects them.
    // Other layouts, like Cyrillic, have no such codes: there and for signs the
    // place on the keyboard counts.
    if (isLetterOrDigitKey(event.key()))
        return event.key();
    return platform::windowsKeyCodeAt(event.nativeScanCode()).value_or(0);
}

KeyInput keyInput(const QKeyEvent &event)
{
    const bool released = event.type() == QEvent::KeyRelease;
    // Pages see a held key as repeated presses only.
    if (released && event.isAutoRepeat())
        return {};

    CefKeyEvent key;
    key.type = released ? KEYEVENT_KEYUP : KEYEVENT_RAWKEYDOWN;
    key.modifiers = keyFlags(event);
    key.windows_key_code = windowsKeyCode(event);
    key.native_key_code = int(event.nativeScanCode());

    KeyInput input{{key}, {}};
    if (released)
        return input;

    const QString text = typedText(event);
    if (text.size() == 1) {
        key.type = KEYEVENT_CHAR;
        key.character = text.front().unicode();
        key.unmodified_character = key.character;
        key.windows_key_code = key.character;
        input.events.push_back(key);
    } else {
        input.text = text;
    }
    return input;
}

Composition composition(const QInputMethodEvent &event)
{
    Composition result;
    result.commit = event.commitString();
    result.replacementStart = event.replacementStart();
    result.replacementLength = event.replacementLength();
    result.preedit = event.preeditString();
    const int length = int(result.preedit.size());
    result.selection = CefRange(length, length);
    for (const QInputMethodEvent::Attribute &attribute : event.attributes()) {
        if (attribute.type == QInputMethodEvent::Cursor) {
            result.selection = CefRange(attribute.start, attribute.start);
        } else if (attribute.type == QInputMethodEvent::TextFormat && attribute.length > 0) {
            const auto format = attribute.value.value<QTextFormat>().toCharFormat();
            result.underlines.push_back(underline(attribute.start, attribute.length, format));
        }
    }
    if (length > 0 && result.underlines.empty())
        result.underlines.push_back(underline(0, length, {}));
    return result;
}

std::optional<InputMethodEdits> inputMethodEdits(const Composition &input,
                                                 const CefRange &selection, const CefRange &preedit,
                                                 bool composing)
{
    if (input.replacementStart == 0 && input.replacementLength == 0)
        return InputMethodEdits();
    // A newly sent composition can precede CEF's range callback. Its old selection
    // is not a substitute for that unknown composition range.
    const CefRange &base = composing ? preedit : selection;
    if (base == CefRange::InvalidRange())
        return std::nullopt;
    const qint64 left = std::min(base.from, base.to);
    const qint64 right = std::max(base.from, base.to);
    const qint64 start = left + input.replacementStart;
    const qint64 end = start + qMax(0, input.replacementLength);
    const qint64 first = qBound(qint64(0), start, qint64(INT_MAX));
    const qint64 last = qBound(qint64(0), end, qint64(INT_MAX));
    InputMethodEdits result;
    qint64 cursor = left;
    if (first <= left && last >= left) {
        // Replacement touches the hole left by selection/preedit removal.
        result.replacement = CefRange(int(first), int(qMin(qint64(INT_MAX), right + last - left)));
        cursor = first + input.commit.size();
    } else {
        if (left != right)
            result.removal = CefRange(int(left), int(right));
        result.replacement = CefRange(int(first), int(last));
        if (last < left)
            cursor += input.commit.size() - (last - first);
    }
    const int position = int(qBound(qint64(0), cursor, qint64(INT_MAX)));
    result.cursor = CefRange(position, position);
    return result;
}

void PendingInputMethods::append(Composition input)
{
    m_inputs.append(std::move(input));
}

std::optional<ReadyInputMethod> PendingInputMethods::take(const CefRange &selection,
                                                          const CefRange &preedit, bool composing)
{
    if (m_inputs.isEmpty())
        return std::nullopt;
    const Composition &input = m_inputs.first();
    const auto edits = !input.commit.isEmpty() || input.replacementLength != 0
            ? inputMethodEdits(input, selection, preedit, composing)
            : std::optional<InputMethodEdits>(InputMethodEdits());
    if (!edits)
        return std::nullopt;
    return ReadyInputMethod{m_inputs.takeFirst(), *edits};
}

void PendingInputMethods::dropFirst()
{
    if (!m_inputs.isEmpty())
        m_inputs.removeFirst();
}

void PendingInputMethods::clear()
{
    m_inputs.clear();
}

Qt::CursorShape cursorShape(cef_cursor_type_t type)
{
    switch (type) {
    case CT_CROSS:
    case CT_CELL:
        return Qt::CrossCursor;
    case CT_HAND:
        return Qt::PointingHandCursor;
    case CT_IBEAM:
    case CT_VERTICALTEXT:
        return Qt::IBeamCursor;
    case CT_WAIT:
        return Qt::WaitCursor;
    case CT_PROGRESS:
        return Qt::BusyCursor;
    case CT_HELP:
        return Qt::WhatsThisCursor;
    case CT_NORTHRESIZE:
    case CT_SOUTHRESIZE:
    case CT_NORTHSOUTHRESIZE:
        return Qt::SizeVerCursor;
    case CT_EASTRESIZE:
    case CT_WESTRESIZE:
    case CT_EASTWESTRESIZE:
        return Qt::SizeHorCursor;
    case CT_NORTHEASTRESIZE:
    case CT_SOUTHWESTRESIZE:
    case CT_NORTHEASTSOUTHWESTRESIZE:
        return Qt::SizeBDiagCursor;
    case CT_NORTHWESTRESIZE:
    case CT_SOUTHEASTRESIZE:
    case CT_NORTHWESTSOUTHEASTRESIZE:
        return Qt::SizeFDiagCursor;
    case CT_COLUMNRESIZE:
        return Qt::SplitHCursor;
    case CT_ROWRESIZE:
        return Qt::SplitVCursor;
    case CT_MOVE:
    case CT_MIDDLEPANNING:
    case CT_MIDDLE_PANNING_VERTICAL:
    case CT_MIDDLE_PANNING_HORIZONTAL:
    case CT_EASTPANNING:
    case CT_NORTHPANNING:
    case CT_NORTHEASTPANNING:
    case CT_NORTHWESTPANNING:
    case CT_SOUTHPANNING:
    case CT_SOUTHEASTPANNING:
    case CT_SOUTHWESTPANNING:
    case CT_WESTPANNING:
        return Qt::SizeAllCursor;
    case CT_NODROP:
    case CT_NOTALLOWED:
    case CT_DND_NONE:
        return Qt::ForbiddenCursor;
    case CT_GRAB:
        return Qt::OpenHandCursor;
    case CT_GRABBING:
        return Qt::ClosedHandCursor;
    case CT_COPY:
    case CT_DND_COPY:
        return Qt::DragCopyCursor;
    case CT_DND_MOVE:
        return Qt::DragMoveCursor;
    case CT_ALIAS:
    case CT_DND_LINK:
        return Qt::DragLinkCursor;
    case CT_NONE:
        return Qt::BlankCursor;
    default:
        return Qt::ArrowCursor;
    }
}

QCursor cursor(cef_cursor_type_t type, const CefCursorInfo &custom)
{
    if (type != CT_CUSTOM || !custom.buffer || custom.size.width <= 0 || custom.size.height <= 0)
        return QCursor(cursorShape(type));
    const QImage image(static_cast<const uchar *>(custom.buffer), custom.size.width,
                       custom.size.height, qsizetype(custom.size.width) * 4,
                       QImage::Format_ARGB32_Premultiplied);
    const qreal scale = custom.image_scale_factor > 0 ? custom.image_scale_factor : 1;
    QPixmap pixmap = QPixmap::fromImage(image.copy());
    pixmap.setDevicePixelRatio(scale);
    return QCursor(pixmap, qRound(custom.hotspot.x / scale), qRound(custom.hotspot.y / scale));
}

ClickCounter::ClickCounter(std::chrono::milliseconds interval, int distance)
    : m_interval(interval), m_distance(distance)
{
}

int ClickCounter::press(Qt::MouseButton button, const QPointF &position,
                        std::chrono::milliseconds time)
{
    const QPointF moved = position - m_position;
    const bool again = m_count > 0 && button == m_button && time - m_time <= m_interval
            && std::abs(moved.x()) <= m_distance && std::abs(moved.y()) <= m_distance;
    m_count = again ? m_count % 3 + 1 : 1;
    m_button = button;
    m_position = position;
    m_time = time;
    return m_count;
}

int ClickCounter::current() const
{
    return std::max(m_count, 1);
}

} // namespace wakaba
