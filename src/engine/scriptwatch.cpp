// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "scriptwatch.h"

#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <utility>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

// DevTools wants another number for each message. These are far from those of
// ProtocolClient.
constexpr int firstId = 2000000000;

const QByteArray page;

} // namespace

ScriptWatch::ScriptWatch(Send send, std::chrono::milliseconds patience, QObject *parent)
    : QObject(parent), m_send(std::move(send)), m_lastId(firstId)
{
    m_patience.setSingleShot(true);
    m_patience.setInterval(patience);
    connect(&m_patience, &QTimer::timeout, this, &ScriptWatch::endScripts);
}

void ScriptWatch::connected()
{
    m_processes.insert(page, {});
    findFrames(page);
}

void ScriptWatch::questionRefused()
{
    if (!m_questionFrame)
        return;
    const auto owner = m_frameOwners.constFind(*m_questionFrame);
    if (owner == m_frameOwners.cend())
        ++m_pendingDialogs[*m_questionFrame];
    else
        ++m_processes[*owner].refused;
    if (!m_patience.isActive())
        m_patience.start();
    endLoop();
}

void ScriptWatch::beImpatient()
{
    m_impatient = true;
    // The time in which the user read the question isn't the script's.
    for (Process &process : m_processes)
        process.refused = process.endings = 0;
    for (int &refused : m_pendingDialogs)
        refused = 0;
    m_patience.start();
}

void ScriptWatch::endScripts()
{
    m_patience.stop();
    const QList<QByteArray> sessions = m_processes.keys();
    for (const QByteArray &session : sessions) {
        if (m_processes.value(session).request != 0)
            end(session);
    }
}

void ScriptWatch::pageStarted()
{
    m_patience.stop();
    m_impatient = false;
    m_pendingDialogs.clear();
    m_questionFrame.reset();
    for (Process &process : m_processes)
        process = {};
    checkPageBusy();
}

void ScriptWatch::disconnected()
{
    m_patience.stop();
    m_impatient = false;
    m_questionFrame.reset();
    m_pendingDialogs.clear();
    m_frameOwners.clear();
    m_processes.clear();
    checkPageBusy();
}

bool ScriptWatch::receive(const QByteArray &json)
{
    // Most messages are for others, so they aren't taken apart here.
    constexpr QByteArrayView answerStart("{\"id\":");
    if (json.startsWith(answerStart)) {
        const qsizetype start = answerStart.size();
        const qsizetype end = std::min(json.indexOf(','), json.size());
        const int id = json.mid(start, end - start).toInt();
        if (id <= firstId)
            return false;
        answered(id);
        return true;
    }
    if (!json.startsWith("{\"method\":\"Target.")
        && !json.startsWith("{\"method\":\"Runtime.executionContext")
        && !json.startsWith("{\"method\":\"Page.javascriptDialogOpening\""))
        return false;

    const QJsonObject message = QJsonDocument::fromJson(json).object();
    const QJsonObject params = message.value("params"_L1).toObject();
    const QString method = message.value("method"_L1).toString();
    const QByteArray session = message.value("sessionId"_L1).toString().toLatin1();
    if (method == "Runtime.executionContextCreated"_L1) {
        const QByteArray frame = params.value("context"_L1)
                                         .toObject()
                                         .value("auxData"_L1)
                                         .toObject()
                                         .value("frameId"_L1)
                                         .toString()
                                         .toLatin1();
        if (!frame.isEmpty() && m_processes.contains(session))
            frameOwned(frame, session);
        // The page inspector needs these events too.
        return false;
    }
    if (method == "Runtime.executionContextsCleared"_L1) {
        if (m_processes.contains(session))
            forgetFrames(session);
        return false;
    }
    if (method == "Page.javascriptDialogOpening"_L1) {
        const QString type = params.value("type"_L1).toString();
        if (type == "alert"_L1 || type == "confirm"_L1 || type == "prompt"_L1)
            dialogOpened(params.value("frameId"_L1).toString().toLatin1());
        else
            m_questionFrame.reset();
        return true;
    }
    const QByteArray attached = params.value("sessionId"_L1).toString().toLatin1();
    if (method == "Target.attachedToTarget"_L1) {
        m_processes.insert(attached, {});
        findFrames(attached);
    } else if (method == "Target.detachedFromTarget"_L1 && !attached.isEmpty()
               && m_processes.contains(attached)) {
        forgetFrames(attached);
        m_processes.remove(attached);
    }
    return method.startsWith("Target."_L1);
}

bool ScriptWatch::isPageBusy() const
{
    return m_processes.value(page).request != 0;
}

int ScriptWatch::send(const QByteArray &session, const QByteArray &method, const QByteArray &params)
{
    const int id = ++m_lastId;
    QByteArray json = "{\"id\":" + QByteArray::number(id) + ",\"method\":\"" + method + '"';
    if (!params.isEmpty())
        json += ",\"params\":" + params;
    if (session != page)
        json += ",\"sessionId\":\"" + session + '"';
    m_send(json + '}');
    return id;
}

void ScriptWatch::askWhoAsked()
{
    if (!m_questionFrame)
        return;
    const auto owner = m_frameOwners.constFind(*m_questionFrame);
    if (owner != m_frameOwners.cend())
        ask(*owner);
}

void ScriptWatch::ask(const QByteArray &session)
{
    const auto it = m_processes.find(session);
    if (it == m_processes.end() || it->request != 0)
        return;
    // Before it is sent, for the same reason.
    *it = {.request = m_lastId + 1, .endings = it->endings};
    // It needs no script, so the page can't notice.
    send(session, "Runtime.getIsolateId");
}

void ScriptWatch::end(const QByteArray &session)
{
    const auto it = m_processes.find(session);
    if (it == m_processes.end() || std::exchange(it->isEnding, true))
        return;
    const int endings = ++it->endings;
    send(session, "Runtime.terminateExecution");
    if (endings != mostEndings)
        return;
    if (session == page)
        emit pageHopeless();
    else
        send(session, "Emulation.setScriptExecutionDisabled", R"({"value":true})");
}

void ScriptWatch::endLoop()
{
    const QList<QByteArray> sessions = m_processes.keys();
    for (const QByteArray &session : sessions) {
        const Process process = m_processes.value(session);
        if (process.request != 0 && process.refused >= messagesOfALoop)
            end(session);
    }
}

void ScriptWatch::findFrames(const QByteArray &session)
{
    send(session, "Runtime.enable");
    send(session, "Page.enable");
    send(session, "Target.setAutoAttach",
         R"({"autoAttach":true,"waitForDebuggerOnStart":false,"flatten":true,)"
         R"("filter":[{"type":"iframe"}]})");
}

void ScriptWatch::dialogOpened(const QByteArray &frame)
{
    m_questionFrame.reset();
    if (frame.isEmpty())
        return;
    m_questionFrame = frame;
    if (!m_frameOwners.contains(frame) && !m_pendingDialogs.contains(frame))
        m_pendingDialogs.insert(frame, 0);
    askWhoAsked();
    checkPageBusy();
}

void ScriptWatch::frameOwned(const QByteArray &frame, const QByteArray &session)
{
    m_frameOwners.insert(frame, session);
    if (!m_pendingDialogs.contains(frame))
        return;
    const int refused = m_pendingDialogs.take(frame);
    ask(session);
    m_processes[session].refused += refused;
    if ((m_impatient || refused != 0) && !m_patience.isActive())
        m_patience.start();
    checkPageBusy();
    endLoop();
}

void ScriptWatch::forgetFrames(const QByteArray &session)
{
    const QList<QByteArray> frames = m_frameOwners.keys(session);
    for (const QByteArray &frame : frames) {
        m_frameOwners.remove(frame);
        m_pendingDialogs.remove(frame);
    }
    // Unresolved ownership must not survive a context replacement.
    m_pendingDialogs.clear();
    m_questionFrame.reset();
    const auto process = m_processes.find(session);
    if (process != m_processes.end())
        *process = {.endings = process->endings};
    if (std::ranges::none_of(m_processes, [](const Process &p) { return p.request != 0; }))
        m_patience.stop();
    checkPageBusy();
}

void ScriptWatch::answered(int id)
{
    for (Process &process : m_processes) {
        if (process.request == id)
            process = {.endings = process.endings};
    }
    if (m_pendingDialogs.isEmpty()
        && std::ranges::none_of(m_processes, [](const Process &p) { return p.request != 0; }))
        m_patience.stop();
    checkPageBusy();
}

void ScriptWatch::checkPageBusy()
{
    const bool isBusy = isPageBusy();
    if (std::exchange(m_wasPageBusy, isBusy) != isBusy)
        emit pageBusyChanged();
}

} // namespace wakaba
