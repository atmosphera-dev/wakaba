// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pagedialogs.h"

#include <chrono>
#include <utility>

namespace wakaba {

namespace {

// Longer than anything that is read, and short enough to lay out at once.
constexpr qsizetype longestMessage = 2000;

constexpr std::chrono::milliseconds noticedAfter{400};

} // namespace

QString siteName(const QUrl &address)
{
    // blob:https://example.org/... belongs to the site inside it.
    if (address.scheme() == u"blob")
        return siteName(QUrl(address.path(QUrl::FullyEncoded)));
    const QString host = address.host(QUrl::FullyEncoded);
    if (host.isEmpty() || address.port() == -1)
        return host;
    const bool isUsual = (address.scheme() == u"http" && address.port() == 80)
            || (address.scheme() == u"https" && address.port() == 443);
    const QString shown = host.contains(u':') ? u'[' + host + u']' : host;
    return isUsual ? host : shown + u':' + QString::number(address.port());
}

QString askingSite(const QUrl &asking, const QList<PageFrame> &frames)
{
    QString result = siteName(asking);
    if (!result.isEmpty())
        return result;
    for (const PageFrame &frame : frames) {
        if (frame.address != asking)
            continue;
        for (qsizetype i = frame.parent; i >= 0; i = frames[i].parent) {
            const QString site = siteName(frames[i].address);
            if (site.isEmpty() || site == result)
                continue;
            if (!result.isEmpty())
                return {};
            result = site;
        }
    }
    return result;
}

QString shownMessage(const QString &message)
{
    QString result = message.left(longestMessage);
    // Not in the middle of a character of two units.
    if (!result.isEmpty() && result.back().isHighSurrogate())
        result.chop(1);
    const bool isCut = result.size() < message.size();
    result.removeIf([](QChar c) {
        const ushort code = c.unicode();
        const bool reorders = (code >= 0x202a && code <= 0x202e)
                || (code >= 0x2066 && code <= 0x2069) || code == 0x200e || code == 0x200f
                || code == 0x061c;
        const bool isControl = c.category() == QChar::Other_Control && c != u'\n' && c != u'\t';
        return reorders || isControl;
    });
    return isCut ? result + QStringLiteral("...") : result;
}

PageDialogs::PageDialogs(QObject *parent) : QObject(parent)
{
    m_untilNoticed.setSingleShot(true);
    m_untilNoticed.setInterval(noticedAfter);
    connect(&m_untilNoticed, &QTimer::timeout, this, [this] {
        m_isStopping = true;
        emit stoppingChanged();
    });
}

PageDialogs::~PageDialogs()
{
    end();
}

bool PageDialogs::canSilence() const
{
    const Kind shown = kind();
    return m_asked > 1 && (shown == Kind::Alert || shown == Kind::Confirm || shown == Kind::Prompt);
}

void PageDialogs::accept(const QString &text)
{
    finish(true, text);
}

void PageDialogs::dismiss()
{
    finish(false);
}

void PageDialogs::silence()
{
    m_silenced = true;
    emit silenced();
    finish(false);
    checkStopping();
}

bool PageDialogs::ask(Kind kind, const QString &site, const QString &message,
                      const QString &suggestion, Answer answer)
{
    if (m_silenced || m_leaving || m_question) {
        emit refused();
        return false;
    }
    ++m_asked;
    show({kind, site, shownMessage(message), shownMessage(suggestion), std::move(answer)});
    return true;
}

void PageDialogs::askToLeave(bool isReload, Answer answer)
{
    // The page's own question would never be answered otherwise.
    dismiss();
    if (std::exchange(m_agreedBefore, false) && !m_closing) {
        answer(true, {});
        return;
    }
    const Kind kind = m_closing ? Kind::Close : isReload ? Kind::Reload : Kind::Leave;
    show({kind, {}, {}, {}, std::move(answer)});
}

void PageDialogs::withdraw()
{
    if (std::exchange(m_question, std::nullopt))
        emit changed();
}

void PageDialogs::end()
{
    m_leaving = true;
    if (!m_question)
        return;
    const Question question = *std::exchange(m_question, std::nullopt);
    const bool leaving = question.kind == Kind::Leave || question.kind == Kind::Reload
            || question.kind == Kind::Close;
    // Cancelling is not an answer from the kid. Neither branch of the waiting script may
    // run effects after its tab has been taken away.
    if (!leaving)
        emit endScriptWanted();
    question.answer(leaving, {});
}

void PageDialogs::leave(bool closing)
{
    m_leaving = true;
    m_closing = closing;
    m_startsOver = true;
    if (m_question || m_silenced)
        emit endScriptWanted();
    dismiss();
}

void PageDialogs::stay()
{
    m_leaving = false;
    m_closing = false;
    m_startsOver = false;
}

void PageDialogs::followLink()
{
    m_startsOver = true;
}

void PageDialogs::pageStarted()
{
    withdraw();
    m_leaving = false;
    m_closing = false;
    m_agreed = false;
    m_agreedBefore = false;
    if (std::exchange(m_startsOver, false)) {
        m_asked = 0;
        m_silenced = false;
        emit startedOver();
    }
    checkStopping();
}

void PageDialogs::setPageBusy(bool busy)
{
    m_isPageBusy = busy;
    checkStopping();
}

void PageDialogs::loadingEnded()
{
    if (!m_closing)
        m_leaving = false;
}

void PageDialogs::show(Question question)
{
    m_question = std::move(question);
    emit changed();
}

void PageDialogs::finish(bool accepted, const QString &text)
{
    if (!m_question)
        return;
    const Question question = *std::exchange(m_question, std::nullopt);
    const bool isAboutLeaving = question.kind == Kind::Leave || question.kind == Kind::Reload
            || question.kind == Kind::Close;
    if (isAboutLeaving && !accepted)
        stay();
    if (isAboutLeaving)
        m_agreed = accepted && question.kind != Kind::Close;
    emit changed();
    // Last: the page goes on, and may ask the next question at once.
    question.answer(accepted, text);
    if (question.kind == Kind::Close && !accepted)
        emit stayed();
}

void PageDialogs::checkStopping()
{
    if (m_silenced && m_isPageBusy) {
        if (!m_isStopping && !m_untilNoticed.isActive())
            m_untilNoticed.start();
        return;
    }
    m_untilNoticed.stop();
    if (std::exchange(m_isStopping, false))
        emit stoppingChanged();
}

} // namespace wakaba
