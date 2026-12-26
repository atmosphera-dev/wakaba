// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "windowtabs.h"

#include "popuppolicy.h"
#include "popuprequest.h"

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
    connect(view, &PageView::arrived, this, [this, tab] { setBlocked(tab, std::nullopt); });
    connect(view, &PageView::closed, this, [this, tab] { remove(tab); });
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
    PageView *view = m_pages.value(tab).view;
    if (!view || !view->requestClose())
        remove(tab);
}

void WindowTabs::remove(TabId tab)
{
    // The page can say that it is closed before requestClose() has returned.
    if (!close(tab))
        return;
    m_pages.remove(tab);
    emit popupBlockedChanged();
    if (rowCount() == 0)
        emit emptied();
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
