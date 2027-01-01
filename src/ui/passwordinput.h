// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "passwordhandover.h"
#include "secrettext.h"

#include <QColor>
#include <QFont>
#include <QQuickPaintedItem>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

QT_BEGIN_NAMESPACE
class QTextLayout;
QT_END_NAMESPACE

namespace wakaba {

// One line to type a password in. Qt's own TextInput is not used because its text
// can be read by everybody, it tells assistive programs the old text when it is
// cleared, and Undo brings that text back.
//
// The password leaves only through a submission signal, to the first one who takes it. There
// is no property for it, no copying and no undo. It is gone after submitting, and
// when the item is no longer visible.
class PasswordInput : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    // Whether the text itself is shown and not dots.
    Q_PROPERTY(bool shown READ isShown WRITE setShown NOTIFY shownChanged)
    // Nothing can be typed or submitted.
    Q_PROPERTY(bool readOnly READ isReadOnly WRITE setReadOnly NOTIFY readOnlyChanged)
    Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY fontChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(QColor selectionColor READ selectionColor WRITE setSelectionColor NOTIFY
                       selectionColorChanged)
    Q_PROPERTY(QColor selectedTextColor READ selectedTextColor WRITE setSelectedTextColor NOTIFY
                       selectedTextColorChanged)

public:
    explicit PasswordInput(QQuickItem *parent = nullptr);

    bool isShown() const { return m_shown; }
    void setShown(bool shown);
    bool isReadOnly() const { return m_readOnly; }
    void setReadOnly(bool readOnly);
    QFont font() const { return m_font; }
    void setFont(const QFont &font);
    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    QColor selectionColor() const { return m_selectionColor; }
    void setSelectionColor(const QColor &color);
    QColor selectedTextColor() const { return m_selectedTextColor; }
    void setSelectedTextColor(const QColor &color);

    // Sends the password and forgets it. Does nothing when there is none.
    Q_INVOKABLE void submit();
    // Offer both passwords for the duration of one signal, or neither.
    Q_INVOKABLE void submitWith(wakaba::PasswordInput *next);
    Q_INVOKABLE void wipe();
    Q_INVOKABLE bool isEmpty() const { return m_text.isEmpty(); }
    // Whether the same was typed in both.
    Q_INVOKABLE bool hasSameText(wakaba::PasswordInput *other) const;

    void paint(QPainter *painter) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;

signals:
    // Only valid while this is being handled; see PasswordHandover.
    void submitted(wakaba::PasswordHandover *password);
    void pairSubmitted(wakaba::PasswordHandover *current, wakaba::PasswordHandover *next);
    // The kid changed the text.
    void edited();
    void shownChanged();
    void readOnlyChanged();
    void fontChanged();
    void colorChanged();
    void selectionColorChanged();
    void selectedTextColorChanged();

protected:
    bool event(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void inputMethodEvent(QInputMethodEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void itemChange(ItemChange change, const ItemChangeData &data) override;
    void geometryChange(const QRectF &now, const QRectF &before) override;

private:
    // Whether the key was one that edits or moves.
    bool handleKey(const QKeyEvent *event);
    bool editText(const QKeyEvent *event);
    void layOut(QTextLayout &layout) const;
    QRectF cursorRectangle() const;
    int positionAt(qreal x) const;
    // To be called after every change of the text or the cursor.
    void refresh();
    void restartBlinking();

    SecretText m_text;
    PasswordHandover m_handover;
    bool m_shown = false;
    bool m_readOnly = false;
    QFont m_font;
    QColor m_color = Qt::black;
    QColor m_selectionColor = Qt::darkBlue;
    QColor m_selectedTextColor = Qt::white;
    // How far the text is moved to the left, so that the cursor is visible.
    qreal m_scrolled = 0;
    QTimer m_blinking;
    bool m_cursorOn = false;
};

} // namespace wakaba
