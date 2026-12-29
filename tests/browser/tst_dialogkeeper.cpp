// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "dialogkeeper.h"
#include "quickdialogsurface.h"

#include <QDBusConnection>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QTest>
#include <QThread>

#include <map>
#include <memory>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

// What the portal shows a dialog for.
class Request : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.portal.Request")

public slots:
    void Close() { emit closed(); }

signals:
    void closed();
};

// Has the requests of this program, as the portal of the desktop does. In a thread of its
// own, because the program waits for its answers.
class FakePortal : public QObject
{
    Q_OBJECT

public:
    FakePortal() : m_bus(QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"portal"_s))
    {
        moveToThread(&m_thread);
        m_thread.start();
    }
    ~FakePortal() override
    {
        QMetaObject::invokeMethod(
                this, [this] { m_requests.clear(); }, Qt::BlockingQueuedConnection);
        m_thread.quit();
        m_thread.wait();
        m_bus.unregisterService(u"org.freedesktop.portal.Desktop"_s);
        QDBusConnection::disconnectFromBus(u"portal"_s);
    }

    bool isThere() { return m_bus.registerService(u"org.freedesktop.portal.Desktop"_s); }
    void add(const QString &name)
    {
        QMetaObject::invokeMethod(
                this,
                [this, name] {
                    auto request = std::make_unique<Request>();
                    connect(
                            request.get(), &Request::closed, this,
                            [this, name] { m_requests.erase(name); }, Qt::QueuedConnection);
                    const QString program =
                            QDBusConnection::sessionBus().baseService().mid(1).replace(u'.', u'_');
                    m_bus.registerObject(
                            u"/org/freedesktop/portal/desktop/request/%1/%2"_s.arg(program, name),
                            request.get(), QDBusConnection::ExportAllSlots);
                    m_requests[name] = std::move(request);
                },
                Qt::BlockingQueuedConnection);
    }
    QStringList open()
    {
        QStringList names;
        QMetaObject::invokeMethod(
                this,
                [&] {
                    for (const auto &[name, request] : m_requests)
                        names << name;
                },
                Qt::BlockingQueuedConnection);
        return names;
    }

private:
    QDBusConnection m_bus;
    QThread m_thread;
    std::map<QString, std::unique_ptr<Request>> m_requests;
};

// Qt's dialog with a portal: it can ask for one, but not close it.
class PortalDialog : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool visible MEMBER m_visible)

public:
    PortalDialog(FakePortal &portal, const QString &name) : m_portal(portal), m_name(name) { }

    void answer() { m_visible = false; }

public slots:
    void open()
    {
        m_visible = true;
        m_portal.add(m_name);
    }
    void close() { m_visible = false; }

private:
    FakePortal &m_portal;
    QString m_name;
    bool m_visible = false;
};

class Exposures : public QObject
{
public:
    int count = 0;

protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        count += event->type() == QEvent::Expose;
        return false;
    }
};

} // namespace

class TestDialogKeeper : public QObject
{
    Q_OBJECT

private:
    QQmlEngine m_qml;

    std::unique_ptr<QQuickWindow> windowWithDialog()
    {
        QQmlComponent component(&m_qml);
        component.setData(R"(
            import QtQuick
            import QtQuick.Dialogs
            Window {
                width: 700
                height: 500
                Item { FolderDialog { objectName: "dialog" } }
            })",
                          {});
        auto window =
                std::unique_ptr<QQuickWindow>(qobject_cast<QQuickWindow *>(component.create()));
        if (!window)
            qFatal("%s", qPrintable(component.errorString()));
        return window;
    }
    static QuickDialogSurface surface(QQuickWindow *window)
    {
        return QuickDialogSurface::find(window, "QQuickFolderDialogImpl");
    }

private slots:
    void initTestCase() { QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs); }

    // Asked for before the window was drawn. What was closed stays closed, however often the
    // window is drawn afterwards.
    void staysClosed()
    {
        const auto window = windowWithDialog();
        auto *dialog = window->findChild<QObject *>(u"dialog"_s);
        QVERIFY(dialog);
        DialogKeeper keeper;
        window->show();
        QVERIFY(!window->isExposed());
        keeper.open(dialog, window.get());
        QuickDialogSurface shown;
        QTRY_VERIFY((shown = surface(window.get())).shown());
        keeper.close();
        QTRY_VERIFY(shown.retired());

        Exposures exposures;
        window->installEventFilter(&exposures);
        for (int width = 710; width < 740; width += 10) {
            const int before = exposures.count;
            window->resize(width, 500);
            QTRY_VERIFY(exposures.count > before);
        }
        QTest::qWait(100);
        QVERIFY(shown.retired());
        QVERIFY(!surface(window.get()).shown());
    }

    void closedBeforeTheWindowIsDrawn()
    {
        const auto window = windowWithDialog();
        auto *dialog = window->findChild<QObject *>(u"dialog"_s);
        DialogKeeper keeper;
        window->show();
        keeper.open(dialog, window.get());
        keeper.close();
        QTRY_VERIFY(window->isExposed());
        QTest::qWait(100);
        QVERIFY(!dialog->property("visible").toBool());
        // And again, now that it is drawn.
        keeper.open(dialog, window.get());
        QTRY_VERIFY(surface(window.get()).shown());
    }

    void closesItsOwnRequest()
    {
        FakePortal portal;
        if (!portal.isThere())
            QSKIP("Needs a D-Bus session without a portal");
        // Not made by Qt, or for a dialog nobody here knows.
        portal.add(u"other"_s);
        portal.add(u"qt1"_s);
        PortalDialog first(portal, u"qt2"_s);
        PortalDialog second(portal, u"qt3"_s);
        PortalDialog third(portal, u"qt4"_s);
        DialogKeeper one, two, three;
        one.open(&first, nullptr);
        two.open(&second, nullptr);
        three.open(&third, nullptr);
        QCOMPARE(portal.open(), QStringList({u"other"_s, u"qt1"_s, u"qt2"_s, u"qt3"_s, u"qt4"_s}));
        one.close();
        QTRY_COMPARE(portal.open(), QStringList({u"other"_s, u"qt1"_s, u"qt3"_s, u"qt4"_s}));
        three.close();
        QTRY_COMPARE(portal.open(), QStringList({u"other"_s, u"qt1"_s, u"qt3"_s}));
        // The kid has answered this one.
        second.answer();
        two.close();
        QTest::qWait(100);
        QCOMPARE(portal.open(), QStringList({u"other"_s, u"qt1"_s, u"qt3"_s}));
    }

    void closesWithItsOwner()
    {
        FakePortal portal;
        if (!portal.isThere())
            QSKIP("Needs a D-Bus session without a portal");
        PortalDialog dialog(portal, u"qt1"_s);
        {
            DialogKeeper keeper;
            keeper.open(&dialog, nullptr);
            QCOMPARE(portal.open(), QStringList{u"qt1"_s});
        }
        QTRY_COMPARE(portal.open(), QStringList());
    }
};

QTEST_MAIN(TestDialogKeeper)
#include "tst_dialogkeeper.moc"
