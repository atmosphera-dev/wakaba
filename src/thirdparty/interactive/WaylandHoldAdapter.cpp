// SPDX-License-Identifier: LGPL-3.0-or-later
#include "WaylandHoldAdapter.h"

#include <QGuiApplication>
#include <QtGui/qguiapplication_platform.h>

#if defined(IA_HAS_WAYLAND_HOLD) && QT_CONFIG(wayland)
#include "pointer-gestures-client.h"
#include <wayland-client.h>

#include <algorithm>
#include <cstring>
#endif

namespace InterActive {

#if defined(IA_HAS_WAYLAND_HOLD) && QT_CONFIG(wayland)

struct WaylandHoldAdapter::Connection {
    WaylandHoldAdapter *adapter;
    wl_display *display;
    wl_registry *registry = nullptr;
    wl_callback *sync = nullptr;
    wl_seat *seat = nullptr;
    wl_pointer *pointer = nullptr;
    zwp_pointer_gestures_v1 *gestures = nullptr;
    zwp_pointer_gesture_hold_v1 *hold = nullptr;
    uint32_t seatGlobal = 0;
    uint32_t gesturesGlobal = 0;

    void bindRegistry();
    void updateHold();
    void releaseHold();
    void releasePointer();
    void releaseSeat();
    void releaseGestures();
    void releaseRegistry();
    void teardown();

    static void addGlobal(void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t version);
    static void removeGlobal(void *data, wl_registry *registry, uint32_t name);
    static void registryReady(void *data, wl_callback *callback, uint32_t serial);
    static void seatCapabilities(void *data, wl_seat *seat, uint32_t capabilities);
    static void seatName(void *, wl_seat *, const char *) {}
    static void holdBegin(void *data, zwp_pointer_gesture_hold_v1 *, uint32_t serial,
                          uint32_t time, wl_surface *surface, uint32_t fingers);
    static void holdEnd(void *data, zwp_pointer_gesture_hold_v1 *, uint32_t serial,
                        uint32_t time, int32_t cancelled);
};

namespace {

wl_display *currentDisplay()
{
    if (auto *native = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>())
        return native->display();
    return nullptr;
}

} // namespace

void WaylandHoldAdapter::Connection::bindRegistry()
{
    // Qt dispatches the display's default queue on the GUI thread. Never
    // read, dispatch or round-trip independently on this connection.
    static const wl_registry_listener registryListener{addGlobal, removeGlobal};
    static const wl_callback_listener syncListener{registryReady};
    registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &registryListener, this);
    sync = wl_display_sync(display);
    wl_callback_add_listener(sync, &syncListener, this);
    wl_display_flush(display);
}

void WaylandHoldAdapter::Connection::updateHold()
{
    if (!hold && pointer && gestures) {
        static const zwp_pointer_gesture_hold_v1_listener listener{holdBegin, holdEnd};
        hold = zwp_pointer_gestures_v1_get_hold_gesture(gestures, pointer);
        zwp_pointer_gesture_hold_v1_add_listener(hold, &listener, this);
    }
    wl_display_flush(display);
}

void WaylandHoldAdapter::Connection::releaseHold()
{
    if (hold)
        zwp_pointer_gesture_hold_v1_destroy(hold);
    hold = nullptr;
}

void WaylandHoldAdapter::Connection::releasePointer()
{
    releaseHold();
    if (pointer) {
        if (wl_pointer_get_version(pointer) >= WL_POINTER_RELEASE_SINCE_VERSION)
            wl_pointer_release(pointer);
        else
            wl_pointer_destroy(pointer);
    }
    pointer = nullptr;
}

void WaylandHoldAdapter::Connection::releaseSeat()
{
    releasePointer();
    if (seat) {
        if (wl_seat_get_version(seat) >= WL_SEAT_RELEASE_SINCE_VERSION)
            wl_seat_release(seat);
        else
            wl_seat_destroy(seat);
    }
    seat = nullptr;
    seatGlobal = 0;
}

void WaylandHoldAdapter::Connection::releaseGestures()
{
    releaseHold();
    if (gestures)
        zwp_pointer_gestures_v1_release(gestures);
    gestures = nullptr;
    gesturesGlobal = 0;
}

void WaylandHoldAdapter::Connection::releaseRegistry()
{
    if (sync)
        wl_callback_destroy(sync);
    if (registry)
        wl_registry_destroy(registry);
    sync = nullptr;
    registry = nullptr;
}

void WaylandHoldAdapter::Connection::teardown()
{
    releaseSeat();
    releaseGestures();
    releaseRegistry();
    wl_display_flush(display);
    display = nullptr;
}

void WaylandHoldAdapter::Connection::addGlobal(void *data, wl_registry *registry, uint32_t name,
                                              const char *interface, uint32_t version)
{
    auto *self = static_cast<Connection *>(data);
    if (!self->seat && std::strcmp(interface, wl_seat_interface.name) == 0) {
        static const wl_seat_listener listener{seatCapabilities, seatName};
        self->seat = static_cast<wl_seat *>(wl_registry_bind(registry, name, &wl_seat_interface, std::min(version, 5u)));
        self->seatGlobal = name;
        wl_seat_add_listener(self->seat, &listener, self);
        wl_display_flush(self->display);
    } else if (!self->gestures && version >= 3 && std::strcmp(interface, zwp_pointer_gestures_v1_interface.name) == 0) {
        self->gestures = static_cast<zwp_pointer_gestures_v1 *>(
            wl_registry_bind(registry, name, &zwp_pointer_gestures_v1_interface, 3));
        self->gesturesGlobal = name;
        self->updateHold();
    }
}

void WaylandHoldAdapter::Connection::removeGlobal(void *data, wl_registry *, uint32_t name)
{
    auto *self = static_cast<Connection *>(data);
    if (name == self->seatGlobal)
        self->releaseSeat();
    else if (name == self->gesturesGlobal)
        self->releaseGestures();
    else
        return;
    wl_display_flush(self->display);
}

void WaylandHoldAdapter::Connection::registryReady(void *data, wl_callback *callback, uint32_t)
{
    auto *self = static_cast<Connection *>(data);
    wl_callback_destroy(callback);
    self->sync = nullptr;
}

void WaylandHoldAdapter::Connection::seatCapabilities(void *data, wl_seat *seat, uint32_t capabilities)
{
    auto *self = static_cast<Connection *>(data);
    if (!(capabilities & WL_SEAT_CAPABILITY_POINTER)) {
        self->releasePointer();
        wl_display_flush(self->display);
        return;
    }
    if (self->pointer)
        return;

    // This pointer only enables hold events. Qt still owns all ordinary
    // pointer and wheel delivery on its separate pointer.
    static const wl_pointer_listener listener = [] {
        wl_pointer_listener callbacks{};
        callbacks.enter = [](void *, wl_pointer *, uint32_t, wl_surface *, wl_fixed_t, wl_fixed_t) {};
        callbacks.leave = [](void *, wl_pointer *, uint32_t, wl_surface *) {};
        callbacks.motion = [](void *, wl_pointer *, uint32_t, wl_fixed_t, wl_fixed_t) {};
        callbacks.button = [](void *, wl_pointer *, uint32_t, uint32_t, uint32_t, uint32_t) {};
        callbacks.axis = [](void *, wl_pointer *, uint32_t, uint32_t, wl_fixed_t) {};
        callbacks.frame = [](void *, wl_pointer *) {};
        callbacks.axis_source = [](void *, wl_pointer *, uint32_t) {};
        callbacks.axis_stop = [](void *, wl_pointer *, uint32_t, uint32_t) {};
        callbacks.axis_discrete = [](void *, wl_pointer *, uint32_t, int32_t) {};
        return callbacks;
    }();
    self->pointer = wl_seat_get_pointer(seat);
    wl_pointer_add_listener(self->pointer, &listener, self);
    self->updateHold();
}

void WaylandHoldAdapter::Connection::holdBegin(void *data, zwp_pointer_gesture_hold_v1 *, uint32_t,
                                             uint32_t time, wl_surface *, uint32_t fingers)
{
    auto *self = static_cast<Connection *>(data);
    emit self->adapter->holdBegan(time, fingers);
}

void WaylandHoldAdapter::Connection::holdEnd(void *data, zwp_pointer_gesture_hold_v1 *, uint32_t,
                                           uint32_t time, int32_t cancelled)
{
    auto *self = static_cast<Connection *>(data);
    emit self->adapter->holdEnded(time, cancelled != 0);
}

#else

struct WaylandHoldAdapter::Connection {};

#endif

WaylandHoldAdapter *WaylandHoldAdapter::instance()
{
    if (!qGuiApp)
        return nullptr;
    auto *adapter = qGuiApp->findChild<WaylandHoldAdapter *>(Qt::FindDirectChildrenOnly);
    if (!adapter)
        adapter = new WaylandHoldAdapter(qGuiApp);
    adapter->ensureConnected();
    return adapter;
}

WaylandHoldAdapter::WaylandHoldAdapter(QObject *parent)
    : QObject(parent)
{
    connect(qGuiApp, &QCoreApplication::aboutToQuit, this, &WaylandHoldAdapter::shutdown);
}

WaylandHoldAdapter::~WaylandHoldAdapter() = default;

void WaylandHoldAdapter::ensureConnected()
{
#if defined(IA_HAS_WAYLAND_HOLD) && QT_CONFIG(wayland)
    if (m_shuttingDown)
        return;
    auto *display = currentDisplay();
    if (m_connection && m_connection->display == display)
        return;

    // Reconnection invalidates all proxies on the old display at once.
    // Forget them without marshaling destroy requests on a dead display.
    m_connection.reset();
    if (display) {
        m_connection.reset(new Connection{this, display});
        m_connection->bindRegistry();
    }
#endif
}

void WaylandHoldAdapter::shutdown()
{
    m_shuttingDown = true;
#if defined(IA_HAS_WAYLAND_HOLD) && QT_CONFIG(wayland)
    if (m_connection && m_connection->display == currentDisplay())
        m_connection->teardown();
    m_connection.reset();
#endif
}

} // namespace InterActive
