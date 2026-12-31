// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "browserwindow.h"

#include "activitywatcher.h"
#include "computersettings.h"
#include "entryclosing.h"
#include "frameaction.h"
#include "profileholders.h"

#include <QQmlComponent>
#include <QQuickWindow>

namespace wakaba {

using namespace Qt::StringLiterals;

BrowserWindow::BrowserWindow(const Shared &shared, QObject *parent)
    : QObject(parent),
      m_shared(shared),
      m_entries(shared.entries),
      m_controller(shared.sessions, shared.settings)
{
    m_controller.setCreateDispatch([this](std::function<void()> work) {
        if (m_window)
            new FrameAction(m_window, std::move(work));
        else
            m_controller.cancelPendingCreate();
    });
    connect(&m_controller, &ProfilesController::unlockStarted, this,
            [this](const QUuid &profile) { m_shared.holders.expect(m_entries.window(), profile); });
    connect(&m_controller, &ProfilesController::createStarted, this,
            [this] { m_shared.holders.expectNew(m_entries.window()); });
    const auto tellIcons = [this] {
        const ComputerSettings &computer = m_shared.computer;
        m_controller.setOtherIcons({computer.noProfileIcon(), computer.guestIcon()});
    };
    connect(&m_shared.computer, &ComputerSettings::changed, this, tellIcons);
    tellIcons();
}

BrowserWindow::~BrowserWindow()
{
    // Before what it shows.
    if (m_window) {
        m_window->disconnect(this);
        delete m_window.data();
    }
}

bool BrowserWindow::show(bool welcoming)
{
    QObject *object = m_shared.component.createWithInitialProperties({
            {u"entries"_s, QVariant::fromValue(&m_entries)},
            {u"controller"_s, QVariant::fromValue(&m_controller)},
            {u"holders"_s, QVariant::fromValue(&m_shared.holders)},
            {u"closing"_s, QVariant::fromValue(&m_shared.closing)},
            {u"computer"_s, QVariant::fromValue(&m_shared.computer)},
            {u"welcoming"_s, welcoming},
    });
    m_window = qobject_cast<QQuickWindow *>(object);
    if (!m_window) {
        qWarning("%s", qPrintable(m_shared.component.errorString()));
        delete object;
        return false;
    }
    new ActivityWatcher(m_window, [this] { m_entries.noteActivity(); }, m_window);
    connect(m_window, SIGNAL(newWindowRequested()), this, SIGNAL(newWindowRequested()));
    connect(m_window, SIGNAL(linkWindowRequested(int, QVariant, QUrl)), this,
            SIGNAL(linkWindowRequested(int, QVariant, QUrl)));
    connect(m_window, SIGNAL(attentionWanted()), this, SLOT(bringForward()));
    connect(m_window, &QObject::destroyed, this, &BrowserWindow::lost);
    return true;
}

void BrowserWindow::open(const QUrl &address, const QUrl &otherAddress)
{
    QMetaObject::invokeMethod(m_window, "open", Q_ARG(QUrl, address), Q_ARG(QUrl, otherAddress));
}

void BrowserWindow::noteStarted(qint64 started)
{
    QMetaObject::invokeMethod(m_window, "noteStarted", Q_ARG(qreal, qreal(started)));
}

void BrowserWindow::openNotAnAddress(const QString &text)
{
    QMetaObject::invokeMethod(m_window, "openNotAnAddress", Q_ARG(QString, text));
}

bool BrowserWindow::openIn(const Place &place, const StartAddress &start)
{
    if (EntryKind(m_entries.kind()) != place.kind || m_entries.profile() != place.profile) {
        bool possible = false;
        QMetaObject::invokeMethod(m_window, "canChangePlace", Q_RETURN_ARG(bool, possible));
        if (!possible)
            return false;
        m_entries.show(place);
    }
    // First only what lies over the pages goes.
    if (!openFromOutside({}))
        return false;
    m_entries.addLink(start.address.first, start.address.otherwise, start.notAnAddress,
                      start.started);
    return true;
}

bool BrowserWindow::openFromOutside(const StartAddress &start)
{
    bool opened = false;
    return QMetaObject::invokeMethod(m_window, "openFromOutside", Q_RETURN_ARG(bool, opened),
                                     Q_ARG(QUrl, start.address.first),
                                     Q_ARG(QUrl, start.address.otherwise),
                                     Q_ARG(QString, start.notAnAddress),
                                     Q_ARG(qreal, qreal(start.started)))
            && opened;
}

void BrowserWindow::bringForward()
{
    if (!m_window)
        return;
    m_window->setWindowStates(m_window->windowStates() & ~Qt::WindowMinimized);
    m_window->raise();
    m_window->requestActivate();
}

void BrowserWindow::leave()
{
    m_controller.cancelPendingCreate();
    if (m_window)
        m_window->hide();
    // Its pages and downloads end while there is still somebody to end them.
    m_shared.entries.removeWindow(m_entries.window());
}

bool BrowserWindow::isWelcoming() const
{
    return m_window && m_window->property("welcoming").toBool();
}

} // namespace wakaba
