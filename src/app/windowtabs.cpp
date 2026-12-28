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

void WindowTabs::setKeepLastTab(bool keep)
{
    if (m_keepLastTab == keep)
        return;
    m_keepLastTab = keep;
    emit keepLastTabChanged();
}

void WindowTabs::setView(qint64 tab, PageView *view)
{
    if (rowOf(tab) < 0)
        return;
    m_pages[tab].view = view;
    const auto update = [this, tab] { updateLabel(tab); };
    connect(view, &PageView::titleChanged, this, update);
    connect(view, &PageView::shownAddressChanged, this, update);
    connect(view, &PageView::addressChanged, this, update);
    connect(view, &PageView::loadingChanged, this,
            [this, tab, view] { setLoading(tab, view->isLoading()); });
    connect(view, &PageView::arrived, this, [this, tab] {
        setBlocked(tab, std::nullopt);
        // This one wasn't asked.
        m_pages[tab].mayClose = false;
    });
    connect(view->dialogs(), &PageDialogs::changed, this, [this, tab] { updateAsking(tab); });
    connect(view->files(), &FileRequest::changed, this, [this, tab] { updateAsking(tab); });
    connect(view->dialogs(), &PageDialogs::stayed, this, [this, tab] {
        if (tab == m_asked) {
            stay();
            emit stayed();
        }
    });
    connect(view, &PageView::mayClose, this, [this, tab] { agreed(tab); });
    connect(
            view, &PageView::closed, this,
            [this, tab, original = QPointer(view)] { viewClosed(tab, original); },
            Qt::QueuedConnection);
    connect(view, &PageView::popupAsked, this,
            [this, tab](PopupRequest *request) { answerPopup(tab, *request); });
    update();
}

void WindowTabs::add()
{
    choose(append());
}

void WindowTabs::choose(qint64 tab)
{
    if (tab == activeTab() || !activate(tab))
        return;
    emit popupBlockedChanged();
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
    if (rowCount() == 1 && !m_keepLastTab) {
        emit windowCloseWanted();
        return;
    }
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
    // Publish the owner's replacement before removing the ending delegate,
    // regardless of whether the page, its opener or the kid closed it.
    if (m_keepLastTab && rowCount() == 1)
        add();
    // The page can say that it is closed before requestClose() has returned.
    if (!close(tab))
        return;
    m_pages.remove(tab);
    emit popupBlockedChanged();
    if (tab == m_asked)
        askNext();
    else if (rowCount() == 0)
        emit windowCloseWanted();
}

void WindowTabs::askToClose()
{
    // The question that waits may be in another tab.
    if (m_asked != NoTab) {
        updateAsking(m_asked);
        return;
    }
    for (Page &page : m_pages)
        page.mayClose = false;
    askNext();
}

void WindowTabs::retire()
{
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
    // The kid sees the active one already.
    QList<TabId> tabs{activeTab()};
    for (int row = 0; row < rowCount(); ++row)
        tabs << index(row).data(IdRole).toLongLong();
    for (const TabId tab : tabs) {
        const Page page = m_pages.value(tab);
        if (!page.view || page.mayClose)
            continue;
        m_asked = tab;
        page.view->askToClose();
        return;
    }
    m_asked = NoTab;
    emit mayClose();
}

void WindowTabs::agreed(TabId tab)
{
    const auto page = m_pages.find(tab);
    if (tab != m_asked || page == m_pages.end())
        return;
    page->mayClose = true;
    askNext();
}

void WindowTabs::stay()
{
    m_asked = NoTab;
    for (Page &page : m_pages) {
        if (std::exchange(page.mayClose, false) && page.view)
            page.view->stay();
    }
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
    const TabId opened = openPopup(opener, *popup);
    if (PageView *view = m_pages.value(opened).view)
        view->open(popup->address);
    choose(opened);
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
