// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "passwordinput.h"
#include "windowfortests.h"

#include <QInputMethodEvent>

#include <algorithm>

namespace wakaba {

inline QList<PasswordInput *> passwordInputs(QQuickWindow *window)
{
    QList<PasswordInput *> inputs;
    findItem(window->contentItem(), [&](QQuickItem *item) {
        if (auto *input = qobject_cast<PasswordInput *>(item))
            inputs.append(input);
        return false;
    });
    std::sort(inputs.begin(), inputs.end(), [](const auto *a, const auto *b) {
        return a->mapToScene(QPointF()).y() < b->mapToScene(QPointF()).y();
    });
    return inputs;
}

inline void typeInto(QQuickItem *input, const QString &text)
{
    input->forceActiveFocus(Qt::OtherFocusReason);
    QInputMethodEvent event;
    event.setCommitString(text);
    QCoreApplication::sendEvent(input, &event);
}

// The field itself, and not the row that it is in.
inline QQuickItem *handleField(QQuickWindow *window)
{
    return findItem(window->contentItem(), [](QQuickItem *item) {
        return item->property("label") == u"Handle"_s && item->property("readOnly").isValid();
    });
}

// Keys go to the active window. On Wayland, qWaitForWindowActive() only waits until it is shown.
inline bool makeActive(QQuickWindow *window)
{
    if (!window->isActive())
        window->requestActivate();
    return waitFor([&] { return window->isActive(); });
}

inline bool confirmPasswordWarning(QQuickWindow *window)
{
    if (!makeActive(window))
        return false;
    auto *box = findItem(window->contentItem(), [](QQuickItem *item) {
        return item->inherits("QQuickCheckBox");
    });
    if (!box || box->property("checked").toBool())
        return false;
    box->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(window, Qt::Key_Space);
    return box->property("checked").toBool();
}

inline QList<PasswordInput *> prepareProfileForm(QQuickWindow *window, const QString &handle)
{
    const Window shown(window);
    QQuickItem *start = shown.button(u"Create a profile"_s);
    if (!start)
        return {};
    shown.click(start);
    QQuickItem *handleBox = nullptr;
    if (!QTest::qWaitFor(
                [&] {
                    handleBox = handleField(window);
                    return handleBox && passwordInputs(window).size() == 2;
                },
                patience))
        return {};
    typeInto(handleBox, handle);
    if (!confirmPasswordWarning(window))
        return {};
    return passwordInputs(window);
}

inline bool beginProfile(QQuickWindow *window, const QString &handle, const QString &password)
{
    const auto inputs = prepareProfileForm(window, handle);
    if (inputs.size() != 2)
        return false;
    typeInto(inputs.first(), password);
    typeInto(inputs.last(), password);
    QTest::keyClick(window, Qt::Key_Return);
    return inputs.first()->isEmpty() && inputs.last()->isEmpty();
}

// One character per key, as with a keyboard. The external memory probe must
// not create a whole plaintext password in its synthetic Qt event machinery.
inline void typeSecret(PasswordInput *input, const Password &password)
{
    input->forceActiveFocus(Qt::OtherFocusReason);
    for (const QChar unit : password.text()) {
        QKeyEvent event(QEvent::KeyPress, Qt::Key_unknown, Qt::NoModifier, QString(unit));
        QCoreApplication::sendEvent(input, &event);
    }
}

inline bool submitUnlock(QQuickWindow *window, const QString &password)
{
    const auto inputs = passwordInputs(window);
    if (inputs.size() != 1)
        return false;
    typeInto(inputs.first(), password);
    QTest::keyClick(window, Qt::Key_Return);
    return inputs.first()->isEmpty();
}

} // namespace wakaba
