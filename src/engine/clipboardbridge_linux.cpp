// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "clipboardbridge.h"

#include "clipboardrules.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QHash>
#include <QMimeData>
#include <QObject>
#include <QSocketNotifier>
#include <QScopeGuard>
#include <QTimer>

#include <xcb/res.h>
#include <xcb/xcb.h>
#include <xcb/xfixes.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <optional>
#include <vector>

// The engine's clipboard is the one of the X server, Qt's the one of the
// Wayland compositor.
//
// What a page copies is read from the engine at once. It can't wait until
// somebody pastes: when an X11 window gets the focus, the desktop takes the X11
// clipboard over, and the engine is no longer asked. What was copied elsewhere
// is only read when a page or an X11 program pastes it.
namespace wakaba {

using namespace clipboard;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace {

// Larger contents are sent in parts of this size.
constexpr qsizetype partSize = 256 * 1024;
// A program that stopped reading a large content is given up after this.
constexpr auto readerPatience = 10s;

struct Free
{
    void operator()(void *reply) const { std::free(reply); }
};

template <typename T>
using Reply = std::unique_ptr<T, Free>;

struct Disconnect
{
    void operator()(xcb_connection_t *connection) const { xcb_disconnect(connection); }
};

using Connection = std::unique_ptr<xcb_connection_t, Disconnect>;

// Copied in a page. The type tells the bridge that it is its own work.
class PageCopy : public QMimeData
{
    Q_OBJECT
};

class LinuxClipboardBridge : public QObject, public ClipboardBridge
{
    Q_OBJECT

public:
    LinuxClipboardBridge(Connection connection, int screen);
    ~LinuxClipboardBridge() override;

    bool start();

private:
    // Content that is being read from the owner of the X11 clipboard.
    struct Reading
    {
        xcb_atom_t target = XCB_ATOM_NONE;
        xcb_atom_t property = XCB_ATOM_NONE;
        bool inParts = false;
        QByteArray data;
        // Gets null when the owner refused.
        std::function<void(const QByteArray *)> done;
    };

    // A large content that is being sent to another program.
    struct Sending
    {
        xcb_window_t reader = XCB_WINDOW_NONE;
        xcb_atom_t target = XCB_ATOM_NONE;
        xcb_atom_t property = XCB_ATOM_NONE;
        QByteArray data;
        qsizetype sent = 0;
        std::chrono::steady_clock::time_point lastRead;
    };

    // Requests that wait for the X server.
    xcb_atom_t atom(const QString &name);
    QString atomName(xcb_atom_t atom);
    xcb_window_t selectionOwner(xcb_atom_t selection);
    QByteArray property(xcb_window_t window, xcb_atom_t name, bool remove,
                        xcb_atom_t *type = nullptr);
    uint32_t processOf(xcb_window_t window);
    bool isSatellite();

    bool sameClient(xcb_window_t one, xcb_window_t other) const;
    Owner ownerOf(xcb_window_t window);
    QStringList targetNames(const QByteArray &atoms);

    void handleEvents();
    void handle(const xcb_generic_event_t &event);
    void ownerChanged(xcb_window_t window, xcb_timestamp_t since);
    void elsewhereChanged();
    void focusChanged();

    void update();
    void decide(const QStringList *targets);
    void offer();
    void leave();

    void read(xcb_atom_t target, std::function<void(const QByteArray *)> done);
    void readOn(const xcb_selection_notify_event_t &event);
    void readPart();
    void finishReading(bool worked);
    void stopReading();

    void copyFromPage();
    void copyKinds(QList<std::pair<QString, xcb_atom_t>> wanted);

    void answer(const xcb_selection_request_event_t &request);
    bool put(const xcb_selection_request_event_t &request, xcb_atom_t property);
    void sendPart(const xcb_property_notify_event_t &event);
    void forgetReader(xcb_window_t reader);
    void forgetSlowReaders();

    Connection m_connection;
    xcb_window_t m_root = XCB_WINDOW_NONE;
    xcb_window_t m_window = XCB_WINDOW_NONE;
    uint32_t m_clientMask = 0;
    uint32_t m_process = 0;
    uint8_t m_fixesEvents = 0;
    std::unique_ptr<QSocketNotifier> m_notifier;

    // The names the bridge itself uses, which are few.
    QHash<QString, xcb_atom_t> m_atoms;
    xcb_atom_t m_clipboard = XCB_ATOM_NONE;
    xcb_atom_t m_targets = XCB_ATOM_NONE;
    xcb_atom_t m_timestamp = XCB_ATOM_NONE;
    xcb_atom_t m_incremental = XCB_ATOM_NONE;
    xcb_atom_t m_desktopSelection = XCB_ATOM_NONE;

    State m_state;
    xcb_window_t m_owner = XCB_WINDOW_NONE;
    xcb_timestamp_t m_ownedSince = XCB_CURRENT_TIME;
    // The window that the desktop last offered another clipboard with.
    xcb_window_t m_desktopWindow = XCB_WINDOW_NONE;
    // A page copied while no window of ours had the focus. Compositors only let
    // the program with the focus change the clipboard.
    bool m_pageWaits = false;
    // What was read of a page's copy so far.
    std::unique_ptr<PageCopy> m_copy;

    std::optional<Reading> m_reading;
    int m_readings = 0;
    std::vector<Sending> m_sending;
    QTimer m_readerExpiry;
};

template <typename T>
const T &as(const xcb_generic_event_t &event)
{
    return reinterpret_cast<const T &>(event);
}

const QMimeData *qtContent()
{
    return QGuiApplication::clipboard()->mimeData();
}

QByteArray contentOf(const Kind &kind)
{
    const QMimeData *content = qtContent();
    for (const QString &format : kind.formats) {
        if (const QByteArray data = content ? content->data(format) : QByteArray(); !data.isEmpty())
            return data;
    }
    return {};
}

LinuxClipboardBridge::LinuxClipboardBridge(Connection connection, int screen)
    : m_connection(std::move(connection))
{
    auto screens = xcb_setup_roots_iterator(xcb_get_setup(m_connection.get()));
    for (; screen > 0 && screens.rem > 1; --screen)
        xcb_screen_next(&screens);
    m_root = screens.data->root;
}

LinuxClipboardBridge::~LinuxClipboardBridge()
{
    leave();
}

bool LinuxClipboardBridge::start()
{
    xcb_connection_t *x = m_connection.get();
    const auto *fixes = xcb_get_extension_data(x, &xcb_xfixes_id);
    const auto *resources = xcb_get_extension_data(x, &xcb_res_id);
    if (!fixes || !fixes->present || !resources || !resources->present)
        return false;
    m_fixesEvents = fixes->first_event;
    // Both have to be told which version is used before anything else.
    const Reply<xcb_xfixes_query_version_reply_t> fixesVersion(xcb_xfixes_query_version_reply(
            x, xcb_xfixes_query_version(x, XCB_XFIXES_MAJOR_VERSION, XCB_XFIXES_MINOR_VERSION),
            nullptr));
    const Reply<xcb_res_query_version_reply_t> resourcesVersion(
            xcb_res_query_version_reply(x, xcb_res_query_version(x, 1, 2), nullptr));
    if (!fixesVersion || !resourcesVersion)
        return false;

    m_clientMask = ~xcb_get_setup(x)->resource_id_mask;
    m_window = xcb_generate_id(x);
    const uint32_t events = XCB_EVENT_MASK_PROPERTY_CHANGE;
    xcb_create_window(x, 0, m_window, m_root, 0, 0, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_ONLY,
                      XCB_COPY_FROM_PARENT, XCB_CW_EVENT_MASK, &events);
    m_process = processOf(m_window);

    m_clipboard = atom(u"CLIPBOARD"_s);
    m_targets = atom(u"TARGETS"_s);
    m_timestamp = atom(u"TIMESTAMP"_s);
    m_incremental = atom(u"INCR"_s);
    m_desktopSelection = atom(u"WM_S0"_s);
    if (!m_process || !m_clipboard || !m_targets)
        return false;

    xcb_xfixes_select_selection_input(
            x, m_window, m_clipboard,
            XCB_XFIXES_SELECTION_EVENT_MASK_SET_SELECTION_OWNER
                    | XCB_XFIXES_SELECTION_EVENT_MASK_SELECTION_WINDOW_DESTROY
                    | XCB_XFIXES_SELECTION_EVENT_MASK_SELECTION_CLIENT_CLOSE);

    m_notifier =
            std::make_unique<QSocketNotifier>(xcb_get_file_descriptor(x), QSocketNotifier::Read);
    connect(m_notifier.get(), &QSocketNotifier::activated, this,
            &LinuxClipboardBridge::handleEvents);
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this,
            &LinuxClipboardBridge::elsewhereChanged);
    connect(qGuiApp, &QGuiApplication::focusWindowChanged, this,
             &LinuxClipboardBridge::focusChanged);
    m_readerExpiry.setInterval(readerPatience);
    connect(&m_readerExpiry, &QTimer::timeout, this, &LinuxClipboardBridge::forgetSlowReaders);

    m_owner = selectionOwner(m_clipboard);
    m_state.owner = ownerOf(m_owner);
    m_state.changedSince = true;
    focusChanged();
    return true;
}

xcb_atom_t LinuxClipboardBridge::atom(const QString &name)
{
    if (const auto known = m_atoms.constFind(name); known != m_atoms.cend())
        return *known;
    const QByteArray bytes = name.toLatin1();
    const Reply<xcb_intern_atom_reply_t> reply(xcb_intern_atom_reply(
            m_connection.get(),
            xcb_intern_atom(m_connection.get(), false, uint16_t(bytes.size()), bytes.constData()),
            nullptr));
    if (!reply)
        return XCB_ATOM_NONE;
    m_atoms.insert(name, reply->atom);
    return reply->atom;
}

QString LinuxClipboardBridge::atomName(xcb_atom_t atom)
{
    if (const QString known = m_atoms.key(atom); !known.isEmpty())
        return known;
    const Reply<xcb_get_atom_name_reply_t> reply(xcb_get_atom_name_reply(
            m_connection.get(), xcb_get_atom_name(m_connection.get(), atom), nullptr));
    return reply ? QString::fromLatin1(xcb_get_atom_name_name(reply.get()),
                                       xcb_get_atom_name_name_length(reply.get()))
                 : QString();
}

xcb_window_t LinuxClipboardBridge::selectionOwner(xcb_atom_t selection)
{
    const Reply<xcb_get_selection_owner_reply_t> reply(xcb_get_selection_owner_reply(
            m_connection.get(), xcb_get_selection_owner(m_connection.get(), selection), nullptr));
    return reply ? reply->owner : xcb_window_t(XCB_WINDOW_NONE);
}

QByteArray LinuxClipboardBridge::property(xcb_window_t window, xcb_atom_t name, bool remove,
                                          xcb_atom_t *type)
{
    // The length is counted in units of four bytes.
    constexpr uint32_t everything = 0x1fffffff;
    const Reply<xcb_get_property_reply_t> reply(
            xcb_get_property_reply(m_connection.get(),
                                   xcb_get_property(m_connection.get(), remove, window, name,
                                                    XCB_GET_PROPERTY_TYPE_ANY, 0, everything),
                                   nullptr));
    if (type)
        *type = reply ? reply->type : xcb_atom_t(XCB_ATOM_NONE);
    if (!reply)
        return {};
    return QByteArray(static_cast<const char *>(xcb_get_property_value(reply.get())),
                      xcb_get_property_value_length(reply.get()));
}

// As the X server sees it. Zero when it doesn't know.
uint32_t LinuxClipboardBridge::processOf(xcb_window_t window)
{
    const xcb_res_client_id_spec_t wanted{window, XCB_RES_CLIENT_ID_MASK_LOCAL_CLIENT_PID};
    const Reply<xcb_res_query_client_ids_reply_t> reply(xcb_res_query_client_ids_reply(
            m_connection.get(), xcb_res_query_client_ids(m_connection.get(), 1, &wanted), nullptr));
    if (!reply)
        return 0;
    const auto ids = xcb_res_query_client_ids_ids_iterator(reply.get());
    if (ids.rem < 1 || xcb_res_client_id_value_value_length(ids.data) < 1)
        return 0;
    return *xcb_res_client_id_value_value(ids.data);
}

bool LinuxClipboardBridge::isSatellite()
{
    const QByteArray window = property(m_root, atom(u"_NET_SUPPORTING_WM_CHECK"_s), false);
    if (window.size() != sizeof(xcb_window_t))
        return false;
    xcb_window_t desktop = XCB_WINDOW_NONE;
    std::copy_n(window.constData(), sizeof desktop, reinterpret_cast<char *>(&desktop));
    return property(desktop, atom(u"_NET_WM_NAME"_s), false) == "xwayland-satellite";
}

bool LinuxClipboardBridge::sameClient(xcb_window_t one, xcb_window_t other) const
{
    return one && other && (one & m_clientMask) == (other & m_clientMask);
}

Owner LinuxClipboardBridge::ownerOf(xcb_window_t window)
{
    if (!window)
        return Owner::Nobody;
    if (window == m_window)
        return Owner::Bridge;
    if (sameClient(window, selectionOwner(m_desktopSelection))) {
        m_desktopWindow = window;
        return Owner::Desktop;
    }
    return processOf(window) == m_process ? Owner::Page : Owner::Program;
}

QStringList LinuxClipboardBridge::targetNames(const QByteArray &atoms)
{
    std::vector<xcb_atom_t> list(size_t(atoms.size()) / sizeof(xcb_atom_t));
    std::copy_n(atoms.constData(), list.size() * sizeof(xcb_atom_t),
                reinterpret_cast<char *>(list.data()));
    QStringList names;
    for (const xcb_atom_t entry : list)
        names << atomName(entry);
    return names;
}

void LinuxClipboardBridge::handleEvents()
{
    while (const Reply<xcb_generic_event_t> event{xcb_poll_for_event(m_connection.get())})
        handle(*event);
    xcb_flush(m_connection.get());
    // The X server is gone, and the engine's clipboard with it.
    if (xcb_connection_has_error(m_connection.get()))
        m_notifier->setEnabled(false);
}

void LinuxClipboardBridge::handle(const xcb_generic_event_t &event)
{
    const uint8_t type = event.response_type & 0x7f;
    if (type == m_fixesEvents + XCB_XFIXES_SELECTION_NOTIFY) {
        const auto &change = as<xcb_xfixes_selection_notify_event_t>(event);
        ownerChanged(change.owner, change.selection_timestamp);
        return;
    }
    switch (type) {
    case XCB_SELECTION_REQUEST:
        answer(as<xcb_selection_request_event_t>(event));
        break;
    case XCB_SELECTION_NOTIFY:
        readOn(as<xcb_selection_notify_event_t>(event));
        break;
    case XCB_PROPERTY_NOTIFY: {
        const auto &change = as<xcb_property_notify_event_t>(event);
        if (change.state == XCB_PROPERTY_DELETE)
            sendPart(change);
        else if (m_reading && m_reading->inParts && change.window == m_window
                 && change.atom == m_reading->property)
            readPart();
        break;
    }
    case XCB_DESTROY_NOTIFY:
        forgetReader(as<xcb_destroy_notify_event_t>(event).window);
        break;
    default:
        // Also errors, about windows of programs that ended meanwhile.
        break;
    }
}

void LinuxClipboardBridge::ownerChanged(xcb_window_t window, xcb_timestamp_t since)
{
    m_owner = window;
    m_state.owner = ownerOf(window);
    m_state.changedSince = false;
    m_ownedSince = since;
    stopReading();
    if (m_state.owner != Owner::Page)
        update();
    else if (m_state.focused)
        copyFromPage();
    else
        m_pageWaits = true;
}

void LinuxClipboardBridge::elsewhereChanged()
{
    if (qobject_cast<const PageCopy *>(qtContent()))
        return;
    m_state.changedSince = true;
    stopReading();
    update();
}

void LinuxClipboardBridge::focusChanged()
{
    m_state.focused = QGuiApplication::focusWindow();
    if (m_state.focused && m_pageWaits)
        copyFromPage();
    else
        update();
}

void LinuxClipboardBridge::update()
{
    const QMimeData *content = qtContent();
    if (!content || targetsFor(content->formats()).isEmpty())
        m_state.content = Content::Nothing;
    else if (qobject_cast<const PageCopy *>(content))
        m_state.content = Content::FromPage;
    else
        m_state.content = Content::FromElsewhere;
    m_state.desktopFallsBehind = isSatellite();

    switch (nextStep(m_state)) {
    case Step::Nothing:
        break;
    case Step::AskOwner:
        read(m_targets, [this](const QByteArray *atoms) {
            if (!atoms) {
                decide(nullptr);
            } else {
                const QStringList targets = targetNames(*atoms);
                decide(&targets);
            }
        });
        break;
    case Step::Offer:
        offer();
        break;
    }
    // Waiting for replies may have fetched events, which the notifier then
    // doesn't report.
    QMetaObject::invokeMethod(this, &LinuxClipboardBridge::handleEvents, Qt::QueuedConnection);
}

void LinuxClipboardBridge::decide(const QStringList *targets)
{
    if (nextStep(m_state) == Step::AskOwner
        && offersAfterAnswer(m_state.owner, targets, qtContent()->formats(),
                             !m_state.desktopFallsBehind))
        offer();
}

void LinuxClipboardBridge::offer()
{
    // The owner comparison and write must be one transaction on the X server.
    // Nothing that waits on another client belongs inside this short grab.
    xcb_grab_server(m_connection.get());
    const auto releaseServer = qScopeGuard([this] {
        xcb_ungrab_server(m_connection.get());
        xcb_flush(m_connection.get());
    });
    // Qt can hear of an X11 program's copy, passed on by the desktop, before the
    // bridge has seen its new owner. The event for that is still to come.
    if (selectionOwner(m_clipboard) != m_owner)
        return;
    // Even if the bridge has the clipboard already: so others notice the change.
    xcb_set_selection_owner(m_connection.get(), m_window, m_clipboard, m_ownedSince);
}

// Some compositors empty their clipboard when the owner of the X11 one ends.
// They don't when they believe to be the owner themselves.
void LinuxClipboardBridge::leave()
{
    if (m_desktopWindow && selectionOwner(m_clipboard) == m_window) {
        xcb_set_selection_owner(m_connection.get(), m_desktopWindow, m_clipboard, XCB_CURRENT_TIME);
        // Closing the connection right away could lose the request.
        selectionOwner(m_clipboard);
    }
}

void LinuxClipboardBridge::read(xcb_atom_t target, std::function<void(const QByteArray *)> done)
{
    // Another property each time, so that late parts of a reading that was given
    // up can't get mixed in.
    m_readings = (m_readings + 1) % 16;
    m_reading = Reading{
            target, atom(u"WAKABA_CLIPBOARD_%1"_s.arg(m_readings)), false, {}, std::move(done)};
    xcb_delete_property(m_connection.get(), m_window, m_reading->property);
    xcb_convert_selection(m_connection.get(), m_window, m_clipboard, target, m_reading->property,
                          m_ownedSince);
    xcb_flush(m_connection.get());
}

void LinuxClipboardBridge::readOn(const xcb_selection_notify_event_t &event)
{
    if (!m_reading || event.requestor != m_window || event.target != m_reading->target
        || event.time != m_ownedSince)
        return;
    if (event.property != m_reading->property) {
        if (event.property == XCB_ATOM_NONE)
            finishReading(false);
        return;
    }
    xcb_atom_t type = XCB_ATOM_NONE;
    // Reading the property also asks for the first part, if there are parts.
    m_reading->data = property(m_window, m_reading->property, true, &type);
    m_reading->inParts = type == m_incremental;
    if (m_reading->inParts)
        m_reading->data.clear();
    else
        finishReading(type != XCB_ATOM_NONE);
}

void LinuxClipboardBridge::readPart()
{
    const QByteArray part = property(m_window, m_reading->property, true);
    m_reading->data += part;
    if (part.isEmpty())
        finishReading(true);
}

void LinuxClipboardBridge::finishReading(bool worked)
{
    const Reading reading = std::move(*m_reading);
    m_reading.reset();
    reading.done(worked ? &reading.data : nullptr);
}

void LinuxClipboardBridge::stopReading()
{
    m_reading.reset();
    m_copy.reset();
    m_pageWaits = false;
}

void LinuxClipboardBridge::copyFromPage()
{
    stopReading();
    read(m_targets, [this](const QByteArray *atoms) {
        const QStringList targets = atoms ? targetNames(*atoms) : QStringList();
        QList<std::pair<QString, xcb_atom_t>> wanted;
        for (const Kind &kind : kinds()) {
            const auto target = std::ranges::find_if(
                    kind.targets, [&](const QString &name) { return targets.contains(name); });
            if (target != kind.targets.end())
                wanted.emplace_back(kind.format, atom(*target));
        }
        m_copy = std::make_unique<PageCopy>();
        copyKinds(std::move(wanted));
    });
    QMetaObject::invokeMethod(this, &LinuxClipboardBridge::handleEvents, Qt::QueuedConnection);
}

// Reads one kind after the other, then hands all to Qt.
void LinuxClipboardBridge::copyKinds(QList<std::pair<QString, xcb_atom_t>> wanted)
{
    if (!wanted.isEmpty()) {
        const auto [format, target] = wanted.takeFirst();
        read(target, [this, format, wanted](const QByteArray *data) {
            if (data && !data->isEmpty())
                m_copy->setData(format, *data);
            copyKinds(wanted);
        });
        return;
    }
    if (!m_state.focused)
        m_pageWaits = true;
    else if (!m_copy->formats().isEmpty())
        QGuiApplication::clipboard()->setMimeData(m_copy.release());
    m_copy.reset();
}

void LinuxClipboardBridge::answer(const xcb_selection_request_event_t &request)
{
    forgetSlowReaders();
    // Programs from before 1993 name no property.
    const xcb_atom_t property = request.property ? request.property : request.target;
    // The desktop would pass our offer on to the clipboard that it came from.
    const bool worked = request.selection == m_clipboard
            && !sameClient(request.requestor, selectionOwner(m_desktopSelection))
            && put(request, property);

    xcb_selection_notify_event_t reply{};
    reply.response_type = XCB_SELECTION_NOTIFY;
    reply.time = request.time;
    reply.requestor = request.requestor;
    reply.selection = request.selection;
    reply.target = request.target;
    reply.property = worked ? property : xcb_atom_t(XCB_ATOM_NONE);
    xcb_send_event(m_connection.get(), false, request.requestor, XCB_EVENT_MASK_NO_EVENT,
                   reinterpret_cast<const char *>(&reply));
}

bool LinuxClipboardBridge::put(const xcb_selection_request_event_t &request, xcb_atom_t property)
{
    xcb_connection_t *x = m_connection.get();
    if (request.target == m_timestamp) {
        xcb_change_property(x, XCB_PROP_MODE_REPLACE, request.requestor, property, XCB_ATOM_INTEGER,
                            32, 1, &m_ownedSince);
        return true;
    }
    if (request.target == m_targets) {
        std::vector<xcb_atom_t> atoms{m_targets, m_timestamp};
        if (const QMimeData *content = qtContent()) {
            for (const QString &target : targetsFor(content->formats()))
                atoms.push_back(atom(target));
        }
        xcb_change_property(x, XCB_PROP_MODE_REPLACE, request.requestor, property, XCB_ATOM_ATOM,
                            32, uint32_t(atoms.size()), atoms.data());
        return true;
    }

    const Kind *kind = kindOfTarget(atomName(request.target));
    const QByteArray data = kind ? contentOf(*kind) : QByteArray();
    if (data.isEmpty())
        return false;
    if (data.size() <= partSize) {
        xcb_change_property(x, XCB_PROP_MODE_REPLACE, request.requestor, property, request.target,
                            8, uint32_t(data.size()), data.constData());
        return true;
    }

    // The reader deletes the property whenever it wants the next part.
    const uint32_t events = XCB_EVENT_MASK_PROPERTY_CHANGE | XCB_EVENT_MASK_STRUCTURE_NOTIFY;
    xcb_change_window_attributes(x, request.requestor, XCB_CW_EVENT_MASK, &events);
    const auto size = uint32_t(data.size());
    xcb_change_property(x, XCB_PROP_MODE_REPLACE, request.requestor, property, m_incremental, 32, 1,
                        &size);
    std::erase_if(m_sending, [&](const Sending &old) {
        return old.reader == request.requestor && old.property == property;
    });
    m_sending.push_back({request.requestor, request.target, property, data, 0,
                         std::chrono::steady_clock::now()});
    m_readerExpiry.start();
    return true;
}

void LinuxClipboardBridge::sendPart(const xcb_property_notify_event_t &event)
{
    const auto sending = std::ranges::find_if(m_sending, [&](const Sending &one) {
        return one.reader == event.window && one.property == event.atom;
    });
    if (sending == m_sending.end())
        return;
    const qsizetype size = std::min(partSize, sending->data.size() - sending->sent);
    xcb_change_property(m_connection.get(), XCB_PROP_MODE_REPLACE, sending->reader,
                        sending->property, sending->target, 8, uint32_t(size),
                        sending->data.constData() + sending->sent);
    sending->sent += size;
    sending->lastRead = std::chrono::steady_clock::now();
    // The empty part tells the reader that this was all.
    if (size == 0) {
        m_sending.erase(sending);
        if (m_sending.empty())
            m_readerExpiry.stop();
    }
}

void LinuxClipboardBridge::forgetReader(xcb_window_t reader)
{
    std::erase_if(m_sending, [=](const Sending &one) { return one.reader == reader; });
    if (m_sending.empty())
        m_readerExpiry.stop();
}

void LinuxClipboardBridge::forgetSlowReaders()
{
    const auto now = std::chrono::steady_clock::now();
    std::erase_if(m_sending,
                  [=](const Sending &one) { return now - one.lastRead > readerPatience; });
    if (m_sending.empty())
        m_readerExpiry.stop();
}

} // namespace

std::unique_ptr<ClipboardBridge> ClipboardBridge::create(const QByteArray &engineBackend)
{
    if (engineBackend != "x11" || !QGuiApplication::platformName().startsWith("wayland"_L1))
        return nullptr;
    int screen = 0;
    Connection connection(xcb_connect(nullptr, &screen));
    if (xcb_connection_has_error(connection.get()))
        return nullptr;
    auto bridge = std::make_unique<LinuxClipboardBridge>(std::move(connection), screen);
    return bridge->start() ? std::move(bridge) : nullptr;
}

} // namespace wakaba

#include "clipboardbridge_linux.moc"
