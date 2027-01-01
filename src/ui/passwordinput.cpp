// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "passwordinput.h"

#include <QClipboard>
#include <QCursor>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QPainter>
#include <QPointer>
#include <QStyleHints>
#include <QTextLayout>

namespace wakaba {

namespace {

// Whether a key types something. Ctrl alone is for commands; Ctrl with Alt is
// AltGr on some keyboards.
bool typesText(const QKeyEvent &event)
{
    const Qt::KeyboardModifiers modifiers = event.modifiers();
    if (modifiers.testFlag(Qt::ControlModifier) && !modifiers.testFlag(Qt::AltModifier))
        return false;
    return !event.text().isEmpty() && event.text().at(0).category() != QChar::Other_Control;
}

} // namespace

PasswordInput::PasswordInput(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    setFlag(ItemAcceptsInputMethod);
    setAcceptedMouseButtons(Qt::LeftButton);
    setActiveFocusOnTab(true);
#if QT_CONFIG(cursor)
    setCursor(Qt::IBeamCursor);
#endif
    connect(&m_blinking, &QTimer::timeout, this, [this] {
        m_cursorOn = !m_cursorOn;
        update();
    });
    setFont({});
}

void PasswordInput::setShown(bool shown)
{
    if (m_shown == shown)
        return;
    m_shown = shown;
    emit shownChanged();
    refresh();
}

void PasswordInput::setReadOnly(bool readOnly)
{
    if (m_readOnly == readOnly)
        return;
    m_readOnly = readOnly;
    emit readOnlyChanged();
    updateInputMethod(Qt::ImEnabled);
}

void PasswordInput::setFont(const QFont &font)
{
    m_font = font;
    const QFontMetricsF metrics(font);
    setImplicitSize(metrics.averageCharWidth() * 20, metrics.height());
    emit fontChanged();
    refresh();
}

void PasswordInput::setColor(const QColor &color)
{
    m_color = color;
    emit colorChanged();
    update();
}

void PasswordInput::setSelectionColor(const QColor &color)
{
    m_selectionColor = color;
    emit selectionColorChanged();
    update();
}

void PasswordInput::setSelectedTextColor(const QColor &color)
{
    m_selectedTextColor = color;
    emit selectedTextColorChanged();
    update();
}

void PasswordInput::submit()
{
    if (m_readOnly || m_text.isEmpty())
        return;
    m_handover.offer(m_text.take());
    refresh();
    const QPointer<PasswordHandover> handover = &m_handover;
    emit submitted(handover);
    // Whoever handled it may have deleted this item, and the password with it.
    if (handover)
        handover->withdraw();
}

void PasswordInput::submitWith(PasswordInput *next)
{
    if (!next || next == this || m_readOnly || next->m_readOnly || isEmpty() || next->isEmpty())
        return;

    const QPointer<PasswordHandover> current = &m_handover;
    const QPointer<PasswordHandover> replacement = &next->m_handover;
    current->offer(m_text.take());
    replacement->offer(next->m_text.take());
    refresh();
    next->refresh();
    emit pairSubmitted(current, replacement);
    // The receiver may have closed the window.
    if (current)
        current->withdraw();
    if (replacement)
        replacement->withdraw();
}

void PasswordInput::wipe()
{
    m_text.wipe();
    refresh();
}

bool PasswordInput::hasSameText(PasswordInput *other) const
{
    return other && m_text == other->m_text;
}

void PasswordInput::layOut(QTextLayout &layout) const
{
    layout.setFont(m_font);
    layout.setText(m_text.display(m_shown));
    QTextOption option;
    option.setWrapMode(QTextOption::NoWrap);
    layout.setTextOption(option);
    layout.beginLayout();
    layout.createLine();
    layout.endLayout();
}

QRectF PasswordInput::cursorRectangle() const
{
    QTextLayout layout;
    layOut(layout);
    const QTextLine line = layout.lineAt(0);
    const qreal x = line.cursorToX(m_text.toDisplay(m_text.cursor(), m_shown));
    return {x - m_scrolled, (height() - line.height()) / 2, 1, line.height()};
}

int PasswordInput::positionAt(qreal x) const
{
    QTextLayout layout;
    layOut(layout);
    return m_text.fromDisplay(layout.lineAt(0).xToCursor(x + m_scrolled), m_shown);
}

void PasswordInput::refresh()
{
    const QRectF cursor = cursorRectangle();
    if (m_text.isEmpty() || cursor.left() < 0)
        m_scrolled = qMax(0., m_scrolled + cursor.left());
    else if (cursor.right() > width())
        m_scrolled += cursor.right() - width();
    restartBlinking();
    updateInputMethod(Qt::ImCursorRectangle);
    update();
}

void PasswordInput::restartBlinking()
{
    m_cursorOn = hasActiveFocus();
    const int time = QGuiApplication::styleHints()->cursorFlashTime() / 2;
    if (m_cursorOn && time > 0)
        m_blinking.start(time);
    else
        m_blinking.stop();
}

void PasswordInput::paint(QPainter *painter)
{
    QTextLayout layout;
    layOut(layout);
    const QRectF cursor = cursorRectangle();
    painter->setPen(m_color);

    QList<QTextLayout::FormatRange> selection;
    const int start = m_text.toDisplay(m_text.selectionStart(), m_shown);
    const int end = m_text.toDisplay(m_text.selectionEnd(), m_shown);
    if (start != end && hasActiveFocus()) {
        QTextLayout::FormatRange range;
        range.start = start;
        range.length = end - start;
        range.format.setBackground(m_selectionColor);
        range.format.setForeground(m_selectedTextColor);
        selection << range;
    }
    layout.draw(painter, {-m_scrolled, cursor.top()}, selection);
    if (m_cursorOn)
        painter->fillRect(QRectF(qRound(cursor.left()), cursor.top(), 1, cursor.height()), m_color);
}

QVariant PasswordInput::inputMethodQuery(Qt::InputMethodQuery query) const
{
    switch (query) {
    case Qt::ImEnabled:
        return !m_readOnly;
    case Qt::ImHints:
        return int(Qt::ImhHiddenText | Qt::ImhSensitiveData | Qt::ImhNoAutoUppercase
                   | Qt::ImhNoPredictiveText);
    case Qt::ImCursorRectangle:
        return cursorRectangle();
    case Qt::ImFont:
        return m_font;
    default:
        // Never the text around the cursor or the selection.
        return {};
    }
}

bool PasswordInput::event(QEvent *event)
{
    // What is typed here is not a shortcut of the window.
    if (event->type() == QEvent::ShortcutOverride) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (typesText(*key) || key->matches(QKeySequence::Paste)
            || key->matches(QKeySequence::SelectAll)) {
            event->accept();
            return true;
        }
    }
    return QQuickPaintedItem::event(event);
}

bool PasswordInput::handleKey(const QKeyEvent *event)
{
    if (event->matches(QKeySequence::SelectAll))
        m_text.selectAll();
    else if (event->matches(QKeySequence::MoveToPreviousChar))
        m_text.movePrevious(false);
    else if (event->matches(QKeySequence::SelectPreviousChar))
        m_text.movePrevious(true);
    else if (event->matches(QKeySequence::MoveToNextChar))
        m_text.moveNext(false);
    else if (event->matches(QKeySequence::SelectNextChar))
        m_text.moveNext(true);
    else if (event->matches(QKeySequence::MoveToStartOfLine))
        m_text.moveToStart(false);
    else if (event->matches(QKeySequence::SelectStartOfLine))
        m_text.moveToStart(true);
    else if (event->matches(QKeySequence::MoveToEndOfLine))
        m_text.moveToEnd(false);
    else if (event->matches(QKeySequence::SelectEndOfLine))
        m_text.moveToEnd(true);
    else
        return !m_readOnly && editText(event);
    return true;
}

bool PasswordInput::editText(const QKeyEvent *event)
{
    if (event->matches(QKeySequence::Paste))
        m_text.insert(QGuiApplication::clipboard()->text());
    else if (event->key() == Qt::Key_Backspace)
        m_text.removeBefore();
    else if (event->key() == Qt::Key_Delete)
        m_text.removeAfter();
    else if (typesText(*event))
        m_text.insert(event->text());
    else
        return false;
    emit edited();
    return true;
}

void PasswordInput::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        submit();
    } else if (handleKey(event)) {
        refresh();
    } else if (!typesText(*event)) {
        event->ignore();
    }
}

void PasswordInput::inputMethodEvent(QInputMethodEvent *event)
{
    if (!m_readOnly && (!event->commitString().isEmpty() || event->replacementLength() != 0)) {
        m_text.commit(event->commitString(), event->replacementStart(), event->replacementLength());
        refresh();
        emit edited();
    }
    event->accept();
}

void PasswordInput::mousePressEvent(QMouseEvent *event)
{
    forceActiveFocus(Qt::MouseFocusReason);
    setKeepMouseGrab(true);
    m_text.moveTo(positionAt(event->position().x()),
                  event->modifiers().testFlag(Qt::ShiftModifier));
    refresh();
}

void PasswordInput::mouseMoveEvent(QMouseEvent *event)
{
    m_text.moveTo(positionAt(event->position().x()), true);
    refresh();
}

void PasswordInput::mouseDoubleClickEvent(QMouseEvent *)
{
    // Not by word, which would tell where the words are.
    m_text.selectAll();
    refresh();
}

void PasswordInput::itemChange(ItemChange change, const ItemChangeData &data)
{
    if (change == ItemVisibleHasChanged && !data.boolValue)
        wipe();
    else if (change == ItemActiveFocusHasChanged)
        refresh();
    QQuickPaintedItem::itemChange(change, data);
}

void PasswordInput::geometryChange(const QRectF &now, const QRectF &before)
{
    QQuickPaintedItem::geometryChange(now, before);
    refresh();
}

} // namespace wakaba
