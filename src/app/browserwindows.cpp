// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "browserwindows.h"

#include "alloyprofilebackend.h"
#include "engine.h"
#include "entrycontexts.h"
#include "platform.h"

#include <QGuiApplication>
#include <QKeySequence>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QStandardPaths>

#include <algorithm>

namespace wakaba {

BrowserWindows::BrowserWindows(Engine *engine, QObject *parent)
    : BrowserWindows(engine, usualFolder(), parent)
{
}

QString BrowserWindows::usualFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
}

BrowserWindows::BrowserWindows(Engine *engine, const QString &profileDirectory, QObject *parent)
    : QObject(parent),
      m_registry(profileDirectory),
      m_sessions(m_registry, *engine->profiles()),
      m_entries(entryContexts(*engine, m_sessions)),
      m_holders(m_entries, m_sessions, *engine->profiles(), *engine->profiles()),
      m_closing(m_entries, m_holders, m_sessions),
      m_computer(profileDirectory),
      m_startPages(m_sessions,
                   [backend = engine->profiles()](const QUuid &profile) {
                       return backend->context(profile);
                   }),
      m_forgetting(m_entries, m_qml),
      m_component(&m_qml, "Wakaba", "BrowserWindow"),
      m_settings(*engine->profiles()),
      m_quit(QKeySequence(Qt::CTRL | Qt::Key_Q), this)
{
    AlloyProfileBackend *backend = engine->profiles();
    connect(backend, &AlloyProfileBackend::lockedByItself, &m_sessions,
            &ProfileSessions::backendLocked);
    connect(backend, &AlloyProfileBackend::changesLost, &m_sessions,
            &ProfileSessions::noteChangesLost);
    // Before a window shows it.
    connect(backend, &AlloyProfileBackend::contextChanged, &m_startPages, &StartPages::update);
    connect(backend, &AlloyProfileBackend::contextChanged, &m_holders,
            &ProfileHolders::contextChanged);
    // The kid turns away from Wakaba, perhaps to end the session.
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, backend,
            [backend](Qt::ApplicationState state) {
                if (state != Qt::ApplicationActive)
                    backend->saveCookies();
            });
    connect(qGuiApp, &QGuiApplication::focusWindowChanged, this, &BrowserWindows::noteUsed);
    connect(&m_closing, &EntryClosing::windowClosed, this, &BrowserWindows::close);
    connect(&m_closing, &EntryClosing::settled, this, &BrowserWindows::settled);

    // Before any window shows it.
    m_sessions.goOnRemoving();

    m_quit.setContext(Qt::ApplicationShortcut);
    m_quit.setAutoRepeat(false);
    connect(&m_quit, &QShortcut::activated, this, &BrowserWindows::quit);
}

BrowserWindows::~BrowserWindows()
{
    m_windows.clear();
    // Also those that have left, but are not deleted yet.
    qDeleteAll(findChildren<BrowserWindow *>(Qt::FindDirectChildrenOnly));
    m_sessions.lockAll(ProfileSession::LockReason::Closing);
}

BrowserWindow *BrowserWindows::openInitial(const QUrl &address, const QUrl &otherAddress)
{
    if (!address.isEmpty())
        return open(EntryKind::NoProfile, {}, address, otherAddress);
    auto profiles = m_registry.profiles();
    profiles.removeIf([](const Profile &profile) { return profile.halfDeleted; });
    if (!profiles.isEmpty())
        return open(EntryKind::Profile, profiles.first().id);
    return add(make(), true);
}

BrowserWindow *BrowserWindows::openInitial(const StartAddress &start)
{
    if (!start.place.isEmpty()) {
        const auto place = placeIn(m_registry, start.place);
        return place ? openIn(*place, start) : nullptr;
    }
    BrowserWindow *opened = start.notAnAddress.isEmpty()
            ? openInitial(start.address.first, start.address.otherwise)
            : open(EntryKind::NoProfile);
    if (opened && !start.notAnAddress.isEmpty())
        opened->openNotAnAddress(start.notAnAddress);
    if (opened && !start.isEmpty())
        opened->noteStarted(start.started);
    return opened;
}

BrowserWindow *BrowserWindows::openIn(const Place &place, const StartAddress &start)
{
    auto window = make();
    window->entries()->show(place);
    window->entries()->addLink(start.address.first, start.address.otherwise, start.notAnAddress,
                               start.started);
    return add(std::move(window), false);
}

Answer BrowserWindows::openFromOutside(const StartAddress &start, const QByteArray &activation)
{
    if (m_windows.isEmpty())
        return Answer::Later;
    const auto place = placeIn(m_registry, start.place);
    if (!place && !start.place.isEmpty())
        return Answer::UnknownPlace;
    platform::setActivation(activation);
    const auto unused = qScopeGuard([] { platform::setActivation({}); });
    if (m_closing.isBusy()) {
        m_closing.showQuestion();
        return Answer::Later;
    }
    BrowserWindow *window = lastUsed();
    if (start.newWindow) {
        const WindowEntries *used = window->entries();
        window = openIn(place.value_or(Place{EntryKind(used->kind()), used->profile()}), start);
    } else if (place) {
        if (!window->openIn(*place, start))
            window = openIn(*place, start);
    } else if (start.isEmpty())
        window = openAnother();
    else if (!window->openFromOutside(start))
        window = openInitial(start);
    if (window)
        window->bringForward();
    return Answer::Done;
}

BrowserWindow *BrowserWindows::open(EntryKind kind, const QUuid &profile, const QUrl &address,
                                    const QUrl &otherAddress)
{
    auto window = make();
    window->entries()->select(kind, profile);
    BrowserWindow *opened = add(std::move(window), false);
    if (opened && !address.isEmpty())
        opened->open(address, otherAddress);
    return opened;
}

BrowserWindow *BrowserWindows::openLink(EntryKind kind, const QUuid &profile, const QUrl &address)
{
    auto window = make();
    window->entries()->openLink(WindowEntries::Kind(kind), profile, address);
    return add(std::move(window), false);
}

BrowserWindow *BrowserWindows::openAs(const BrowserWindow &other)
{
    auto window = make();
    window->entries()->selectAs(*other.entries());
    return add(std::move(window), other.isWelcoming());
}

BrowserWindow *BrowserWindows::openAnother()
{
    const BrowserWindow *used = lastUsed();
    return used ? openAs(*used) : openInitial();
}

std::unique_ptr<BrowserWindow> BrowserWindows::make()
{
    return std::make_unique<BrowserWindow>(BrowserWindow::Shared{
            m_sessions, m_settings, m_entries, m_holders, m_closing, m_computer, m_component});
}

BrowserWindow *BrowserWindows::add(std::unique_ptr<BrowserWindow> window, bool welcoming)
{
    if (!window->show(welcoming))
        return nullptr;
    BrowserWindow *added = window.release();
    added->setParent(this);
    m_windows.append(added);
    connect(added, &BrowserWindow::newWindowRequested, this, [this, added] { openAs(*added); });
    connect(added, &BrowserWindow::linkWindowRequested, this,
            [this](int kind, const QVariant &profile, const QUrl &address) {
                openLink(EntryKind(kind), profile.toUuid(), address);
            });
    connect(added, &BrowserWindow::lost, this, [this, added] { remove(added); });
    noteUsed(QGuiApplication::focusWindow());
    return added;
}

void BrowserWindows::close(WindowId id)
{
    const auto found =
            std::find_if(m_windows.cbegin(), m_windows.cend(), [id](const BrowserWindow *window) {
                return window->entries()->window() == id;
            });
    if (found != m_windows.cend())
        remove(*found);
}

void BrowserWindows::remove(BrowserWindow *window)
{
    if (!m_windows.removeOne(window))
        return;
    window->leave();
    // It may be in the middle of something.
    window->deleteLater();
    if (m_windows.isEmpty())
        emit allClosed();
}

void BrowserWindows::noteUsed(const QWindow *used)
{
    for (BrowserWindow *window : std::as_const(m_windows)) {
        if (used && window->window() == used) {
            m_used = window;
            m_closing.noteUsed(window->entries()->window());
        }
    }
}

BrowserWindow *BrowserWindows::lastUsed() const
{
    if (m_windows.contains(m_used))
        return m_used;
    return m_windows.isEmpty() ? nullptr : m_windows.last();
}

} // namespace wakaba
