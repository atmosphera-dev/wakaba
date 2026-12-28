// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QTimer>

#include <chrono>
#include <functional>
#include <optional>

namespace wakaba {

// Knows which scripts of a page don't come to an end after they asked something, and ends
// them.
//
// A page and its frames from other sites can each have a process, shared with other tabs.
// Runtime's context events identify a frame's session; Page's dialog event identifies the
// frame that asked. Only that session is probed and may have its execution ended. An
// unrelated busy process is never authority to terminate its script.
class ScriptWatch : public QObject
{
    Q_OBJECT

public:
    using Send = std::function<void(const QByteArray &json)>;

    // How long a script may go on when nobody listens to its messages any more.
    static constexpr std::chrono::milliseconds usualPatience{2000};
    // This many refused messages from one script are a loop, however quick it is.
    static constexpr int messagesOfALoop = 15;
    // After this many ended scripts there is no hope that the next one is better.
    static constexpr int mostEndings = 3;

    explicit ScriptWatch(Send send, std::chrono::milliseconds patience = usualPatience,
                         QObject *parent = nullptr);

    // The page is there. Its frames have to be known before one of them asks: the engine
    // only finishes connecting to a process once no script runs in it.
    void connected();

    // A question isn't shown. Ownership comes from its preceding DevTools dialog event,
    // not from whether a process happens to be busy.
    void questionRefused();
    // The user doesn't want to hear the script any more that asks now.
    void beImpatient();
    // Ends the scripts that asked something and still run.
    void endScripts();

    // There is a new page.
    void pageStarted();
    // Nothing can be sent any more.
    void disconnected();

    // True when the message was meant for this.
    bool receive(const QByteArray &json);

    // Whether the page itself owes an answer. Its frames in other processes don't count.
    bool isPageBusy() const;

signals:
    void pageBusyChanged();
    // The page starts one endless script after the other and can't be used. A frame like that
    // only loses its scripts, so that the page around it can go on.
    void pageHopeless();

private:
    struct Process
    {
        // The request that it owes an answer to, or 0.
        int request = 0;
        // Refused messages since then, or since the user became impatient.
        int refused = 0;
        // It was told to end its script.
        bool isEnding = false;
        // How often that was necessary since the user became impatient.
        int endings = 0;
    };

    int send(const QByteArray &session, const QByteArray &method, const QByteArray &params = {});
    void askWhoAsked();
    void ask(const QByteArray &session);
    void end(const QByteArray &session);
    void endLoop();
    void findFrames(const QByteArray &session);
    void dialogOpened(const QByteArray &frame);
    void frameOwned(const QByteArray &frame, const QByteArray &session);
    void forgetFrames(const QByteArray &session);
    void answered(int id);
    void checkPageBusy();

    Send m_send;
    // By the DevTools session. The page's own has no name.
    QHash<QByteArray, Process> m_processes;
    QHash<QByteArray, QByteArray> m_frameOwners;
    // A dialog can precede its context event. It is not safe to guess its owner.
    QHash<QByteArray, int> m_pendingDialogs;
    std::optional<QByteArray> m_questionFrame;
    QTimer m_patience;
    bool m_impatient = false;
    bool m_wasPageBusy = false;
    int m_lastId;
};

} // namespace wakaba
