// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "windowtabs.h"

#include "popuppolicy.h"
#include "popuprequest.h"

#include <utility>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

bool isWebAddress(const QUrl &address)
{
    return address.scheme() == "http"_L1 || address.scheme() == "https"_L1;
}

// Sites also open empty pages and pages of their own making, and write into them.
bool mayBeOpenedBySite(const QUrl &address)
{
    return address.isEmpty() || isWebAddress(address) || address.scheme() == "about"_L1
            || address.scheme() == "blob"_L1;
}

} // namespace

WindowTabs::WindowTabs(QObject *parent) : TabListModel(parent)
{
    connect(this, &WindowTabs::rowsInserted, this, [this] {
        if (!m_addingReplacement)
            invalidateConsent();
    });
}

void WindowTabs::setView(qint64 tab, PageView *view)
{
    if (rowOf(tab) < 0 || !view)
        return;
    if (PageView *previous = m_pages.value(tab).view) {
        if (previous == view)
            return;
        previous->disconnect(this);
        previous->dialogs()->disconnect(this);
        previous->files()->disconnect(this);
        invalidateConsent();
    }
    m_pages[tab].view = view;
    const auto update = [this, tab] { updateLabel(tab); };
    connect(view, &PageView::titleChanged, this, update);
    connect(view, &PageView::shownAddressChanged, this, update);
    connect(view, &PageView::addressChanged, this, update);
    connect(view, &PageView::loadingChanged, this,
            [this, tab, view] { setLoading(tab, view->isLoading()); });
    connect(view, &PageView::arrived, this, [this, tab, original = QPointer(view)] {
        if (m_pages.value(tab).view != original)
            return;
        setBlocked(tab, std::nullopt);
        // This one wasn't asked. If the last one had not agreed yet, its view asks this one, or
        // its turn is still to come. If it had, only what the kid did since then counts: a page
        // that was on its way, or came by itself, has nothing of the kid's in it.
        Page &page = m_pages[tab];
        if (!page.mayClose || !original->hasGoneOn())
            return;
        page.mayClose = false;
        if (!original->isOwnPage())
            invalidateConsent();
    });
    connect(view->dialogs(), &PageDialogs::changed, this, [this, tab] { updateAsking(tab); });
    connect(view->files(), &FileRequest::changed, this, [this, tab] { updateAsking(tab); });
    connect(view->dialogs(), &PageDialogs::stayed, this, [this, tab] {
        if (tab == m_asked) {
            stay();
            emit stayed();
        }
    });
    connect(view, &PageView::mayClose, this,
            [this, tab, original = QPointer(view)](const QString &question) {
                agreed(tab, original, question);
            });
    connect(view, &PageView::closeRefused, this,
            [this, tab, original = QPointer(view)](const QString &question) {
                refused(tab, original, question);
            });
    connect(
            view, &PageView::closed, this,
            [this, tab, original = QPointer(view)] { viewClosed(tab, original); },
            Qt::QueuedConnection);
    connect(view, &PageView::popupAsked, this,
            [this, tab](PopupRequest *request) { answerPopup(tab, *request); });
    update();
    // Registration may happen inside rowsInserted, before Repeater itemAdded.
    QMetaObject::invokeMethod(this, &WindowTabs::finishReplacement, Qt::QueuedConnection);
    if (m_collecting && m_asked == tab)
        QMetaObject::invokeMethod(this, &WindowTabs::askNext, Qt::QueuedConnection);
}

void WindowTabs::add()
{
    choose(append());
}

void WindowTabs::openLink(const QUrl &address)
{
    if (isWebAddress(address))
        openHere(activeTab(), Popup{.address = address});
}

qint64 WindowTabs::addStarted(qint64 started)
{
    const TabId added = append();
    noteStarted(added, started);
    // Only the last ones in a row: what the kid opened since then stays where it is.
    int row = rowOf(added);
    while (started > 0 && row > 0 && startedAt(row - 1) > started)
        --row;
    moveTo(added, row);
    return added;
}

void WindowTabs::noteStarted(qint64 tab, qint64 started)
{
    if (rowOf(tab) >= 0)
        m_pages[tab].started = started;
}

qint64 WindowTabs::startedAt(int row) const
{
    return m_pages.value(index(row).data(IdRole).toLongLong()).started;
}

bool WindowTabs::activeStartedAfter(qint64 started) const
{
    return started > 0 && startedAt(rowOf(activeTab())) > started;
}

bool WindowTabs::activeAsks() const
{
    return index(rowOf(activeTab())).data(AskingRole).toBool();
}

void WindowTabs::choose(qint64 tab)
{
    if (tab == activeTab() || !activate(tab))
        return;
    emit popupBlockedChanged();
    if (m_replacing != NoTab)
        QMetaObject::invokeMethod(this, &WindowTabs::finishReplacement, Qt::QueuedConnection);
}

void WindowTabs::chooseNext(int distance)
{
    const int count = rowCount();
    if (count == 0)
        return;
    const int row = ((rowOf(activeTab()) + distance) % count + count) % count;
    choose(index(row).data(IdRole).toLongLong());
}

void WindowTabs::moveTo(qint64 tab, int row)
{
    move(tab, row);
}

void WindowTabs::requestClose(qint64 tab)
{
    if (rowOf(tab) < 0)
        return;
    PageView *view = m_pages.value(tab).view;
    if (!view || !view->requestClose())
        remove(tab);
}

void WindowTabs::viewClosed(TabId tab, const QPointer<PageView> &view)
{
    const auto found = m_pages.constFind(tab);
    if (found != m_pages.cend() && found->view == view)
        remove(tab);
}

void WindowTabs::remove(TabId tab)
{
    if (rowOf(tab) < 0)
        return;
    if (tab == m_replacing) {
        finishReplacement();
        return;
    }
    if (tab == m_replacement) {
        const TabId ending = m_replacing;
        m_replacement = NoTab;
        remove(tab);
        if (m_replacing != ending || rowOf(ending) < 0)
            return;
        m_replacing = NoTab;
        if (rowCount() == 1) {
            remove(ending);
            return;
        }
        m_replacing = ending;
        for (int row = 0; row < rowCount(); ++row) {
            const TabId candidate = index(row).data(IdRole).toLongLong();
            if (candidate != ending) {
                m_replacement = candidate;
                break;
            }
        }
        finishReplacement();
        return;
    }
    // Publish the owner's replacement before removing the ending delegate,
    // regardless of whether the page, its opener or the kid closed it.
    if (rowCount() == 1) {
        m_replacing = tab;
        m_addingReplacement = true;
        m_replacement = append();
        m_addingReplacement = false;
        finishReplacement();
        return;
    }
    // The page can say that it is closed before requestClose() has returned.
    if (!close(tab))
        return;
    m_pages.remove(tab);
    emit popupBlockedChanged();
    if (tab == m_asked)
        askNext();
}

void WindowTabs::finishReplacement()
{
    if (m_replacing == NoTab)
        return;
    const TabId target = activeTab() == m_replacing ? m_replacement : activeTab();
    if (!m_pages.value(target).view)
        return;
    const TabId ending = std::exchange(m_replacing, NoTab);
    const TabId replacement = std::exchange(m_replacement, NoTab);
    if (activeTab() == ending)
        choose(replacement);
    remove(ending);
}

void WindowTabs::askToClose(const QString &round)
{
    // The question that waits may be in another tab.
    if (m_collecting && m_asked != NoTab && round == m_round) {
        updateAsking(m_asked);
        return;
    }
    stay();
    m_collecting = true;
    m_round = round;
    m_question = QString::number(++m_request);
    askNext();
}

void WindowTabs::retire()
{
    m_collecting = false;
    m_replacing = NoTab;
    m_replacement = NoTab;
    m_asked = NoTab;
    const auto pages = std::exchange(m_pages, {});
    for (const Page &page : pages) {
        if (page.view)
            page.view->disconnect(this);
    }
    emit retiring();
    for (const Page &page : pages) {
        if (page.view)
            page.view->retire();
    }
    closeAll();
    emit popupBlockedChanged();
}

void WindowTabs::askNext()
{
    if (!m_collecting)
        return;
    // The kid sees the active one already.
    QList<TabId> tabs{activeTab()};
    for (int row = 0; row < rowCount(); ++row)
        tabs << index(row).data(IdRole).toLongLong();
    for (const TabId tab : tabs) {
        const Page page = m_pages.value(tab);
        if (tab == NoTab || page.mayClose || rowOf(tab) < 0)
            continue;
        m_asked = tab;
        if (page.view)
            page.view->askToClose(m_question);
        return;
    }
    m_asked = NoTab;
    emit mayClose(m_round);
}

void WindowTabs::agreed(TabId tab, const QPointer<PageView> &view, const QString &question)
{
    const auto page = m_pages.find(tab);
    if (!m_collecting || question != m_question || tab != m_asked || page == m_pages.end()
        || page->view != view)
        return;
    page->mayClose = true;
    askNext();
}

void WindowTabs::stay()
{
    m_collecting = false;
    m_question.clear();
    m_asked = NoTab;
    for (Page &page : m_pages) {
        page.mayClose = false;
        if (page.view)
            page.view->stay();
    }
}

void WindowTabs::refused(TabId tab, const QPointer<PageView> &view, const QString &question)
{
    if (!m_collecting || question != m_question || tab != m_asked
        || m_pages.value(tab).view != view)
        return;
    stay();
    emit stayed();
}

void WindowTabs::invalidateConsent()
{
    if (!m_collecting)
        return;
    stay();
    emit stayed();
}

void WindowTabs::updateAsking(TabId tab)
{
    const PageView *view = m_pages.value(tab).view;
    if (!view)
        return;
    const PageDialogs::Kind kind = view->dialogs()->kind();
    setAsking(tab,
              kind != PageDialogs::Kind::None || view->files()->kind() != FileRequest::Kind::None);
    // It was the user who wanted to close it.
    if (kind != PageDialogs::Kind::Close)
        return;
    choose(tab);
    if (tab == m_asked)
        emit closingAsked();
}

void WindowTabs::answerPopup(TabId tab, const PopupRequest &request)
{
    if (!mayBeOpenedBySite(request.address) || (!request.native && !isWebAddress(request.address)))
        return;
    const Popup popup{.address = request.address, .sized = request.sized};
    if (decidePopup(request.byUser, request.sized) == PopupAction::Block) {
        // Without an address there would be nothing to open later.
        const Page page = m_pages.value(tab);
        if (isWebAddress(request.address) && !page.blocked && !page.answered)
            setBlocked(tab, popup);
        return;
    }
    const bool stays = request.background || tab != activeTab();
    const TabId opened = openPopup(tab, popup);
    if (PageView *view = m_pages.value(opened).view; view && request.native)
        view->adopt(request);
    else if (view)
        view->open(request.address);
    if (!stays)
        choose(opened);
}

// The new tab beside its opener. Its view is there at once, but without a page.
TabId WindowTabs::openPopup(TabId opener, const Popup &popup)
{
    return decidePopup(true, popup.sized) == PopupAction::OpenLinkedTab
            ? openLinked(opener, popup.address)
            : openBeside(opener, popup.address);
}

// By itself, and not as something of its opener.
void WindowTabs::openHere(TabId opener, const Popup &popup)
{
    const TabId opened = openPopup(opener, popup);
    if (PageView *view = m_pages.value(opened).view)
        view->open(popup.address);
    choose(opened);
}

bool WindowTabs::isPopupBlocked() const
{
    return m_pages.value(activeTab()).blocked.has_value();
}

void WindowTabs::openBlockedPopup()
{
    const TabId opener = activeTab();
    const auto popup = m_pages.value(opener).blocked;
    if (!popup)
        return;
    setBlocked(opener, std::nullopt, true);
    openHere(opener, *popup);
}

void WindowTabs::dismissBlockedPopup()
{
    setBlocked(activeTab(), std::nullopt, true);
}

void WindowTabs::setBlocked(TabId tab, const std::optional<Popup> &popup, bool answered)
{
    const auto page = m_pages.find(tab);
    if (page == m_pages.end())
        return;
    page->blocked = popup;
    page->answered = answered;
    if (tab == activeTab())
        emit popupBlockedChanged();
}

void WindowTabs::updateLabel(TabId tab)
{
    const PageView *view = m_pages.value(tab).view;
    if (!view)
        return;
    const QString shown = view->shownAddress();
    const QUrl address = shown.isEmpty() ? view->address() : QUrl(shown);
    setAddress(tab, address);
    setTitle(tab,
             !view->title().isEmpty()     ? view->title()
                     : !address.isEmpty() ? address.toDisplayString()
                                          : tr("New tab"));
}

} // namespace wakaba
