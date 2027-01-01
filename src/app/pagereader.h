// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "livepage.h"
#include "pageview.h"

#include <QObject>
#include <QPointer>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

namespace wakaba {

struct LivePageForQml
{
    Q_GADGET
    QML_FOREIGN(wakaba::LivePage)
    QML_NAMED_ELEMENT(LivePage)
    QML_UNCREATABLE("A page reader makes it")
};

// Connects a page view with the book: there is a live page as long as the view
// has a page open.
class PageReader : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(wakaba::PageView *view READ view WRITE setView NOTIFY viewChanged)
    // Null while no page is open.
    Q_PROPERTY(wakaba::LivePage *page READ page NOTIFY pageChanged)
    // Whether this tab is shown, independently of whether its source side is open.
    Q_PROPERTY(bool shown READ isShown WRITE setShown NOTIFY shownChanged)

public:
    explicit PageReader(QObject *parent = nullptr);
    ~PageReader() override;

    PageView *view() const;
    void setView(PageView *view);
    LivePage *page() const;
    bool isShown() const { return m_shown; }
    void setShown(bool shown);

signals:
    void viewChanged();
    void pageChanged();
    void shownChanged();

private:
    void open();
    void close();

    QPointer<PageView> m_view;
    // Before the page, which uses it until its end. The view can go first.
    std::shared_ptr<ProtocolTransport> m_transport;
    std::unique_ptr<LivePage> m_page;
    bool m_shown = true;
};

} // namespace wakaba
