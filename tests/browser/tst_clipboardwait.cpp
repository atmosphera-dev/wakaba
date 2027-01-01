// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "clipboardwait.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>
#include <QScopeGuard>
#include <QTest>

#include <glib-unix.h>
#include <xcb/xcb.h>

#include <cstdlib>
#include <cerrno>
#include <cstring>
#include <memory>

using namespace wakaba;
using namespace Qt::StringLiterals;

static bool failStopDescriptor = false;
extern "C" int __real_eventfd(unsigned int, int);
extern "C" int __wrap_eventfd(unsigned int value, int flags)
{
    if (!failStopDescriptor)
        return __real_eventfd(value, flags);
    errno = EMFILE;
    return -1;
}

namespace {

struct Free
{
    void operator()(void *reply) const { std::free(reply); }
};

// Has the clipboard like the engine: with a connection of its own, which only GLib looks
// after, on the thread of Qt.
class Owner
{
public:
    Owner() : m_connection(xcb_connect(nullptr, nullptr))
    {
        const auto screen = xcb_setup_roots_iterator(xcb_get_setup(m_connection)).data;
        m_window = xcb_generate_id(m_connection);
        xcb_create_window(m_connection, 0, m_window, screen->root, 0, 0, 1, 1, 0,
                          XCB_WINDOW_CLASS_INPUT_ONLY, XCB_COPY_FROM_PARENT, 0, nullptr);
        m_targets = atom("TARGETS");
        m_text = atom("UTF8_STRING");
        m_clipboard = atom("CLIPBOARD");
        m_source = g_unix_fd_add(fileDescriptor(), G_IO_IN, &Owner::handleEvents, this);
    }
    ~Owner()
    {
        g_source_remove(m_source);
        xcb_disconnect(m_connection);
    }

    int fileDescriptor() const { return xcb_get_file_descriptor(m_connection); }
    int answers() const { return m_answers; }

    void take()
    {
        xcb_set_selection_owner(m_connection, m_window, m_clipboard, XCB_CURRENT_TIME);
        // Waits until the X server did it.
        std::free(xcb_get_input_focus_reply(m_connection, xcb_get_input_focus(m_connection),
                                            nullptr));
    }
    // Something to read that needs no answer.
    void causeEvent()
    {
        xcb_client_message_event_t event{};
        event.response_type = XCB_CLIENT_MESSAGE;
        event.format = 32;
        event.window = m_window;
        xcb_send_event(m_connection, false, m_window, XCB_EVENT_MASK_NO_EVENT,
                       reinterpret_cast<const char *>(&event));
        xcb_flush(m_connection);
    }

private:
    xcb_atom_t atom(const char *name)
    {
        const std::unique_ptr<xcb_intern_atom_reply_t, Free> reply(xcb_intern_atom_reply(
                m_connection, xcb_intern_atom(m_connection, false, uint16_t(strlen(name)), name),
                nullptr));
        return reply->atom;
    }

    static gboolean handleEvents(int, GIOCondition, void *owner)
    {
        auto *self = static_cast<Owner *>(owner);
        while (const std::unique_ptr<xcb_generic_event_t, Free> event{
                xcb_poll_for_event(self->m_connection)}) {
            if ((event->response_type & 0x7f) == XCB_SELECTION_REQUEST)
                self->answer(*reinterpret_cast<xcb_selection_request_event_t *>(event.get()));
        }
        return G_SOURCE_CONTINUE;
    }

    void answer(const xcb_selection_request_event_t &request)
    {
        ++m_answers;
        if (request.target == m_targets) {
            xcb_change_property(m_connection, XCB_PROP_MODE_REPLACE, request.requestor,
                                request.property, XCB_ATOM_ATOM, 32, 1, &m_text);
        } else {
            xcb_change_property(m_connection, XCB_PROP_MODE_REPLACE, request.requestor,
                                request.property, m_text, 8, 4, "lava");
        }
        xcb_selection_notify_event_t reply{};
        reply.response_type = XCB_SELECTION_NOTIFY;
        reply.time = request.time;
        reply.requestor = request.requestor;
        reply.selection = request.selection;
        reply.target = request.target;
        reply.property = request.property;
        xcb_send_event(m_connection, false, request.requestor, XCB_EVENT_MASK_NO_EVENT,
                       reinterpret_cast<const char *>(&reply));
        xcb_flush(m_connection);
    }

    xcb_connection_t *m_connection;
    xcb_window_t m_window = XCB_WINDOW_NONE;
    xcb_atom_t m_targets = XCB_ATOM_NONE;
    xcb_atom_t m_text = XCB_ATOM_NONE;
    xcb_atom_t m_clipboard = XCB_ATOM_NONE;
    guint m_source = 0;
    int m_answers = 0;
};

} // namespace

class TestClipboardWait : public QObject
{
    Q_OBJECT

private slots:
    // Qt stops this thread while it reads, and only this thread can answer.
    void answersWhileQtWaits()
    {
        if (QGuiApplication::platformName() != u"xcb")
            QSKIP("Needs an X server as the desktop");
        Owner owner;
        const auto wait = ClipboardWait::create({owner.fileDescriptor()});
        QVERIFY(wait);
        owner.take();
        QCOMPARE(QGuiApplication::clipboard()->text(), u"lava"_s);
        QVERIFY(owner.answers() > 0);
        // And again, now that a request was handled.
        owner.take();
        QVERIFY(QGuiApplication::clipboard()->mimeData()->hasText());
        QCOMPARE(QGuiApplication::clipboard()->text(), u"lava"_s);
    }

    // It doesn't hold up the end, also when Qt never handled the last event.
    void endsAtAnyTime()
    {
        if (QGuiApplication::platformName() != u"xcb")
            QSKIP("Needs an X server as the desktop");
        Owner owner;
        for (int round = 0; round < 200; ++round) {
            const auto wait = ClipboardWait::create({owner.fileDescriptor()});
            QVERIFY(wait);
            owner.causeEvent();
            if (round % 3 == 1)
                QTest::qWait(1);
            if (round % 3 == 2)
                QCoreApplication::processEvents();
        }
    }

    void nothingToWatch() { QVERIFY(!ClipboardWait::create({})); }

    void failedStopDescriptorStartsNoWatcher()
    {
        if (QGuiApplication::platformName() != u"xcb")
            QSKIP("Needs an X server as the desktop");
        Owner owner;
        failStopDescriptor = true;
        const auto restore = qScopeGuard([] { failStopDescriptor = false; });
        auto watcher = ClipboardWait::create({owner.fileDescriptor()});
        const bool refused = !watcher;
        // Do not join a broken implementation's uninterruptible thread on test failure.
        if (!refused)
            watcher.release();
        QVERIFY(refused);
    }

    // Also next to an X server that Qt doesn't use.
    void onlyWhereQtWaits()
    {
        if (QGuiApplication::platformName() == u"xcb")
            QSKIP("Needs another platform of Qt");
        QVERIFY(!ClipboardWait::create({0}));
    }
};

int main(int argc, char **argv)
{
    // Like in the program; see platform::prepareProcess().
    qputenv("QT_NO_GLIB", "1");
    QGuiApplication app(argc, argv);
    TestClipboardWait test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_clipboardwait.moc"
