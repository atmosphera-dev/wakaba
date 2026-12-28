// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "clipboardwait.h"

#include "platform.h"

#include <QAbstractNativeEventFilter>
#include <QGuiApplication>
#include <QSemaphore>

#include <poll.h>
#include <sys/eventfd.h>
#include <unistd.h>
#include <xcb/xcb.h>

#include <cstdlib>
#include <thread>
#include <utility>

namespace wakaba {

namespace {

struct Disconnect
{
    void operator()(xcb_connection_t *connection) const { xcb_disconnect(connection); }
};

using Connection = std::unique_ptr<xcb_connection_t, Disconnect>;

// While Qt waits for the content of the clipboard, it still handles what others ask of its
// own clipboard, and shows these requests to event filters like all events. So a second
// thread, which isn't held up, watches for events of the engine and then sends Qt such a
// request. It is for a window of ours, so that the filter knows it. The filter runs on the
// thread of Qt and the engine, and lets the engine handle its events.
//
// When Qt doesn't wait, the filter only does what the message pump does anyway.
class X11ClipboardWait : public ClipboardWait, public QAbstractNativeEventFilter
{
public:
    // The window belongs to Qt's connection, so Qt gets what is sent to it.
    X11ClipboardWait(xcb_connection_t *qt, xcb_window_t window, Connection connection,
                     const std::vector<int> &sources, int stop);
    ~X11ClipboardWait() override;

    bool nativeEventFilter(const QByteArray &type, void *message, qintptr *result) override;

private:
    void watch(std::vector<pollfd> sources);
    void sendRequest();

    xcb_connection_t *m_qt;
    xcb_window_t m_window;
    // Only the second thread uses this one.
    Connection m_connection;
    int m_stop;
    // One for each request that was handled. There is never more than one on its way.
    QSemaphore m_handled;
    std::thread m_thread;
};

X11ClipboardWait::X11ClipboardWait(xcb_connection_t *qt, xcb_window_t window, Connection connection,
                                   const std::vector<int> &sources, int stop)
    : m_qt(qt),
      m_window(window),
      m_connection(std::move(connection)),
      m_stop(stop)
{
    qGuiApp->installNativeEventFilter(this);

    std::vector<pollfd> watched{{m_stop, POLLIN, 0}};
    for (const int source : sources)
        watched.push_back({source, POLLIN, 0});
    m_thread = std::thread([this, watched] { watch(watched); });
}

X11ClipboardWait::~X11ClipboardWait()
{
    eventfd_write(m_stop, 1);
    // For a request that nobody handles any more.
    m_handled.release();
    m_thread.join();
    close(m_stop);
    qGuiApp->removeNativeEventFilter(this);
    xcb_destroy_window(m_qt, m_window);
}

void X11ClipboardWait::watch(std::vector<pollfd> sources)
{
    for (;;) {
        if (poll(sources.data(), sources.size(), -1) < 0)
            continue;
        if (sources.front().revents)
            return;
        bool hasEvents = false;
        for (pollfd &source : sources) {
            hasEvents = hasEvents || source.revents & POLLIN;
            // Closed at the other end, which would be reported again and again.
            if (source.revents & ~POLLIN)
                source.fd = -1;
        }
        if (hasEvents) {
            sendRequest();
            m_handled.acquire();
        }
    }
}

void X11ClipboardWait::sendRequest()
{
    xcb_selection_request_event_t request{};
    request.response_type = XCB_SELECTION_REQUEST;
    request.owner = m_window;
    request.requestor = m_window;
    // One of those that Qt handles while it waits. It isn't about this one.
    request.selection = XCB_ATOM_PRIMARY;
    xcb_send_event(m_connection.get(), false, m_window, XCB_EVENT_MASK_NO_EVENT,
                   reinterpret_cast<const char *>(&request));
    xcb_flush(m_connection.get());
}

bool X11ClipboardWait::nativeEventFilter(const QByteArray &type, void *message, qintptr *)
{
    if (type != "xcb_generic_event_t")
        return false;
    const auto *event = static_cast<const xcb_generic_event_t *>(message);
    if ((event->response_type & 0x7f) != XCB_SELECTION_REQUEST
        || reinterpret_cast<const xcb_selection_request_event_t *>(event)->owner != m_window)
        return false;
    platform::handleEngineEvents();
    m_handled.release();
    return true;
}

xcb_window_t createWindow(xcb_connection_t *connection)
{
    const xcb_window_t window = xcb_generate_id(connection);
    const auto screen = xcb_setup_roots_iterator(xcb_get_setup(connection)).data;
    const auto created = xcb_create_window_checked(connection, 0, window, screen->root, 0, 0, 1, 1,
                                                   0, XCB_WINDOW_CLASS_INPUT_ONLY,
                                                   XCB_COPY_FROM_PARENT, 0, nullptr);
    // Waits for the X server, or another connection could be quicker than this one.
    xcb_generic_error_t *error = xcb_request_check(connection, created);
    const bool worked = !error;
    std::free(error);
    return worked ? window : xcb_window_t(XCB_WINDOW_NONE);
}

} // namespace

std::unique_ptr<ClipboardWait> ClipboardWait::create(const std::vector<int> &engineSources)
{
    const auto *x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
    // Qt's offscreen platform has the interface as well, but no connection.
    xcb_connection_t *qt = x11 ? x11->connection() : nullptr;
    if (!qt || engineSources.empty())
        return nullptr;
    Connection connection(xcb_connect(nullptr, nullptr));
    if (xcb_connection_has_error(connection.get()))
        return nullptr;
    const xcb_window_t window = createWindow(qt);
    if (!window)
        return nullptr;
    const int stop = eventfd(0, EFD_CLOEXEC);
    if (stop < 0) {
        xcb_destroy_window(qt, window);
        return nullptr;
    }
    return std::make_unique<X11ClipboardWait>(qt, window, std::move(connection), engineSources,
                                               stop);
}

} // namespace wakaba
