// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QtQmlIntegration/qqmlintegration.h>

#include <functional>
#include <optional>

namespace wakaba {

// How a site is named to the kid: its host as the address field writes it, with the
// port when it is an unusual one. Empty for an address that names no site.
QString siteName(const QUrl &address);

// One of the frames of a page, the page itself included.
struct PageFrame
{
    QUrl address;
    // The place of the frame around it in the list, or -1.
    qsizetype parent = -1;
};

// The site behind a dialog that the frame with this address asked for. A frame without
// a site of its own, like about:srcdoc, can only have been filled by one of those around
// it. When these are of several sites, nobody is named rather than the wrong one.
QString askingSite(const QUrl &asking, const QList<PageFrame> &frames);

// What a page wrote, made safe to show: not endless, and without characters that
// reorder the text around them.
QString shownMessage(const QString &message);

// The questions one page asks with alert, confirm and prompt, and whether to leave it.
// One at a time; the page stands still until it is answered.
class PageDialogs : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Belongs to a page view")
    Q_PROPERTY(Kind kind READ kind NOTIFY changed)
    // Who asks; see askingSite(). Empty when that isn't known.
    Q_PROPERTY(QString site READ site NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    // What a prompt suggests as its answer.
    Q_PROPERTY(QString suggestion READ suggestion NOTIFY changed)
    // Whether the page asked before, so that silence() can be offered.
    Q_PROPERTY(bool canSilence READ canSilence NOTIFY changed)
    // The messages are stopped, but the script behind them still runs, and nothing else can
    // happen on the page. Usually that is over before anybody notices, and this stays false.
    Q_PROPERTY(bool stopping READ isStopping NOTIFY stoppingChanged)

public:
    enum class Kind {
        None,
        Alert,
        Confirm,
        Prompt,
        // The page may lose what was typed.
        Leave,
        Reload,
        Close,
    };
    Q_ENUM(Kind)

    // Called at most once.
    using Answer = std::function<void(bool accepted, const QString &text)>;

    explicit PageDialogs(QObject *parent = nullptr);
    // Ends an open question; leaving is no longer a choice during teardown.
    ~PageDialogs() override;

    Kind kind() const { return m_question ? m_question->kind : Kind::None; }
    QString site() const { return m_question ? m_question->site : QString(); }
    QString message() const { return m_question ? m_question->message : QString(); }
    QString suggestion() const { return m_question ? m_question->suggestion : QString(); }
    bool canSilence() const;
    bool isStopping() const { return m_isStopping; }

    Q_INVOKABLE void accept(const QString &text = {});
    Q_INVOKABLE void dismiss();
    // Dismisses this question and all later ones until the kid goes somewhere. A page
    // that sends itself elsewhere stays silent.
    Q_INVOKABLE void silence();

    // The page asks. False when it isn't shown and answer won't be called: the page
    // has to go on as if it was dismissed.
    bool ask(Kind kind, const QString &site, const QString &message, const QString &suggestion,
             Answer answer);
    // The page wants to be asked before it is left. Always shown, because it can't trap
    // anybody: leaving ends it. The engine doesn't tell which frame wants it.
    void askToLeave(bool isReload, Answer answer);
    // The kid went somewhere, and Wakaba goes elsewhere instead. If they have agreed to leave
    // the page for that, it can't ask a second time.
    void redirected() { m_agreedBefore = m_agreed; }
    // The engine doesn't need an answer any more.
    void withdraw();
    // The page or its view is ending, not asking permission. Settle the callback before
    // native teardown; no user-facing signals or "stay" may come from this.
    void end();

    // The kid wants to go somewhere else, reload or close the page. Whatever the page
    // asks from now on doesn't hold that up.
    void leave(bool closing = false);
    // The kid stays after all, although the page had nothing against leaving it.
    void stay();
    // The kid followed a link to another site.
    void followLink();
    // A new page is there.
    void pageStarted();
    // Nothing is on its way any more, whether or not there is a new page.
    void loadingEnded();
    // Whether a script that asked something still runs in the page.
    void setPageBusy(bool busy);

signals:
    void changed();
    void stoppingChanged();
    // A question isn't shown. Sent before it is answered, like the next one.
    void refused();
    // The kid stopped the messages.
    void silenced();
    // The kid went somewhere: what they said about the questions of the last page doesn't
    // count any more.
    void startedOver();
    // The kid stays on the page after asking to close it.
    void stayed();
    // The kid leaves a page that asked something. Whatever script did and still runs has to
    // end: a loop would hold up what comes next. Sent before the question is answered.
    void endScriptWanted();

private:
    struct Question
    {
        Kind kind = Kind::None;
        QString site;
        QString message;
        QString suggestion;
        Answer answer;
    };

    void show(Question question);
    void finish(bool accepted, const QString &text = {});
    void checkStopping();

    std::optional<Question> m_question;
    // Questions since the kid last went somewhere.
    int m_asked = 0;
    bool m_silenced = false;
    bool m_leaving = false;
    // Whether the kid said yes to the last question about leaving, and whether that still counts.
    bool m_agreed = false;
    bool m_agreedBefore = false;
    bool m_closing = false;
    bool m_startsOver = false;
    bool m_isPageBusy = false;
    bool m_isStopping = false;
    QTimer m_untilNoticed;
};

} // namespace wakaba
