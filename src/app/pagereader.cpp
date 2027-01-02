// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pagereader.h"

#include "protocoltransport.h"

namespace wakaba {

PageReader::PageReader(QObject *parent) : QObject(parent) { }

PageReader::~PageReader() = default;

PageView *PageReader::view() const
{
    return m_view;
}

void PageReader::setView(PageView *view)
{
    if (m_view == view)
        return;
    if (m_view)
        m_view->disconnect(this);
    close();
    m_view = view;
    if (view) {
        connect(view, &PageView::opened, this, &PageReader::open);
        connect(view, &PageView::closed, this, &PageReader::close);
    }
    emit viewChanged();
}

LivePage *PageReader::page() const
{
    return m_page.get();
}

void PageReader::setShown(bool shown)
{
    if (m_shown == shown)
        return;
    m_shown = shown;
    if (m_page)
        m_page->setMouseEnabled(shown);
    emit shownChanged();
}

void PageReader::open()
{
    close();
    m_transport = m_view->transport();
    m_page = std::make_unique<LivePage>(m_transport.get());
    m_page->setMouseEnabled(m_shown);
    connect(m_view, &PageView::touched, m_page.get(), &LivePage::touchPage);
    connect(m_page.get(), &LivePage::chosen, m_view, &PageView::forgetMovement);
    connect(m_page.get(), &LivePage::contentChanged, m_view->search(), &PageSearch::notePageChange);
    const auto passOn = [this] { m_page->setEngineMessageShown(m_view->isEngineMessage()); };
    passOn();
    connect(m_view, &PageView::ownPageChanged, m_page.get(), passOn);
    emit pageChanged();
    m_page->start();
}

void PageReader::close()
{
    if (!m_page)
        return;
    // Everything in the window lets go of the page before it ends.
    const std::unique_ptr<LivePage> ending = std::move(m_page);
    emit pageChanged();
}

} // namespace wakaba
