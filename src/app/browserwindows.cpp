// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "browserwindows.h"

#include "contexts.h"
#include "engine.h"
#include "profilewindows.h"

#include <QDir>
#include <QKeySequence>
#include <QQuickWindow>
#include <QStandardPaths>

namespace wakaba {

BrowserWindows::BrowserWindows(Engine *engine, QObject *parent)
    : BrowserWindows(engine, QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation),
                     parent)
{
}

BrowserWindows::BrowserWindows(Engine *engine, const QString &profileDirectory, QObject *parent)
    : QObject(parent),
      m_engine(engine),
      m_component(&m_qml, "Wakaba", "BrowserWindow"),
      m_computer(QDir(profileDirectory).filePath(QStringLiteral("settings.json")),
                 [](const QString &id) { return !id.isEmpty(); }),
      m_profiles(std::make_unique<ProfileWindows>(*engine, m_qml, profileDirectory)),
      m_quit(QKeySequence(Qt::CTRL | Qt::Key_Q), this)
{
    m_quit.setContext(Qt::ApplicationShortcut);
    m_quit.setAutoRepeat(false);
    connect(&m_quit, &QShortcut::activated, &m_windows, &OpenWindows::quit);
}

BrowserWindows::~BrowserWindows() = default;

QQuickWindow *BrowserWindows::openProfiles()
{
    QQuickWindow *window = m_profiles->open();
    if (!window || m_windows.windows().contains(window))
        return window;
    connect(window, SIGNAL(guestWindowRequested()), this, SLOT(openEmptyGuest()));
    connect(window, SIGNAL(noProfileWindowRequested()), this, SLOT(openEmpty()));
    connect(window, SIGNAL(quitRequested()), &m_windows, SLOT(quit()));
    m_windows.add(window);
    return window;
}

QQuickWindow *BrowserWindows::open(const QUrl &address, const QUrl &otherAddress)
{
    return openWindow(m_engine->createNoProfileContext(), false, address, otherAddress);
}

QQuickWindow *BrowserWindows::openInitial(const QUrl &address, const QUrl &otherAddress)
{
    return address.isEmpty() && m_profiles->hasProfiles() ? openProfiles()
                                                          : open(address, otherAddress);
}

QQuickWindow *BrowserWindows::openGuest(const QUrl &address)
{
    return openWindow(m_engine->createGuestContext(), true, address);
}

QQuickWindow *BrowserWindows::openWindow(BrowsingContext *context, bool guest, const QUrl &address,
                                         const QUrl &otherAddress)
{
    QObject *object = m_component.createWithInitialProperties({
            {QStringLiteral("context"), QVariant::fromValue(context)},
            {QStringLiteral("guest"), guest},
            {QStringLiteral("address"), address},
            {QStringLiteral("otherAddress"), otherAddress},
    });
    auto *window = qobject_cast<QQuickWindow *>(object);
    if (!window) {
        qWarning("%s", qPrintable(m_component.errorString()));
        delete object;
        delete context;
        return nullptr;
    }
    context->endWith(window);
    connect(window, SIGNAL(guestWindowRequested()), this, SLOT(openEmptyGuest()));
    connect(window, SIGNAL(noProfileWindowRequested()), this, SLOT(openEmpty()));
    connect(window, SIGNAL(profilesWindowRequested()), this, SLOT(openEmptyProfiles()));
    connect(window, SIGNAL(quitRequested()), &m_windows, SLOT(quit()));
    m_windows.add(window);
    return window;
}

void BrowserWindows::openEmpty()
{
    open();
}

void BrowserWindows::openEmptyGuest()
{
    openGuest();
}

void BrowserWindows::openEmptyProfiles()
{
    openProfiles();
}

} // namespace wakaba
