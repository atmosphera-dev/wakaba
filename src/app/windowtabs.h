// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "pageview.h"
#include "tablistmodel.h"

#include <QHash>
#include <QPointer>
#include <QtQmlIntegration/qqmlintegration.h>

#include <optional>

namespace wakaba {

struct TabListModelForQml
{
    Q_GADGET
    QML_FOREIGN(wakaba::TabListModel)
    QML_ANONYMOUS
};

// The tabs of a browser window with their pages. Who shows the tabs makes a page view for
// each as soon as it appears in the list; the rest happens here.
class WindowTabs : public TabListModel
{
    Q_OBJECT
    QML_ELEMENT
    // Whether the page in the active tab wanted to open another one without being asked to.
    Q_PROPERTY(bool popupBlocked READ isPopupBlocked NOTIFY popupBlockedChanged)

public:
    explicit WindowTabs(QObject *parent = nullptr);

    // Tells which view belongs to a tab.
    Q_INVOKABLE void setView(qint64 tab, wakaba::PageView *view);

    // Opens an empty tab at the end and makes it the active one.
    Q_INVOKABLE void add();
    // Opens a link of the active tab in one beside it, which is the active one then. The site
    // isn't told where the kid came from.
    Q_INVOKABLE void openLink(const QUrl &address);
    // The same without making it the active one, for what another program wanted at this moment.
    // It goes before those that were wanted later, but came earlier. Its view is there at once.
    Q_INVOKABLE qint64 addStarted(qint64 started);
    Q_INVOKABLE void noteStarted(qint64 tab, qint64 started);
    Q_INVOKABLE bool activeStartedAfter(qint64 started) const;
    // Whether the page in the active tab waits for an answer.
    Q_INVOKABLE bool activeAsks() const;
    Q_INVOKABLE void choose(qint64 tab);
    // Goes to the tab this many places further, in a circle.
    Q_INVOKABLE void chooseNext(int distance);
    Q_INVOKABLE void moveTo(qint64 tab, int row);
    // The page may ask before it closes, and the tab stays as long as the page does. An empty
    // one takes the place of the last tab.
    Q_INVOKABLE void requestClose(qint64 tab);

    // Asks all pages whether the window may be closed, one after the other, but closes
    // nothing. mayClose() follows, unless the user stays at one of them; then the others
    // aren't asked, and stayed() follows. Whoever keeps the window open after mayClose()
    // has to call stay().
    Q_INVOKABLE void askToClose(const QString &round = {});
    Q_INVOKABLE void stay();
    Q_INVOKABLE void retire();

    bool isPopupBlocked() const;
    // Opens what was blocked in the active tab after all.
    Q_INVOKABLE void openBlockedPopup();
    Q_INVOKABLE void dismissBlockedPopup();

signals:
    void retiring();
    void popupBlockedChanged();
    // See askToClose().
    void mayClose(const QString &round);
    void stayed();
    // A page asks something about that. Its tab is the active one now.
    void closingAsked();

private:
    struct Popup
    {
        QUrl address;
        bool sized = false;
    };
    struct Page
    {
        QPointer<PageView> view;
        // Only the first one, however often the page tries.
        std::optional<Popup> blocked;
        // Whether the kid has answered that. Then this page isn't worth another word.
        bool answered = false;
        // When another program wanted it. Zero for all other tabs.
        qint64 started = 0;
        // Whether it has nothing against closing the window.
        bool mayClose = false;
    };

    qint64 startedAt(int row) const;
    void answerPopup(TabId tab, const PopupRequest &request);
    TabId openPopup(TabId opener, const Popup &popup);
    void openHere(TabId opener, const Popup &popup);
    void setBlocked(TabId tab, const std::optional<Popup> &popup, bool answered = false);
    void updateLabel(TabId tab);
    void updateAsking(TabId tab);
    void askNext();
    void agreed(TabId tab, const QPointer<PageView> &view, const QString &question);
    void refused(TabId tab, const QPointer<PageView> &view, const QString &question);
    void invalidateConsent();
    void finishReplacement();
    void remove(TabId tab);
    void viewClosed(TabId tab, const QPointer<PageView> &view);

    QHash<TabId, Page> m_pages;
    bool m_collecting = false;
    bool m_addingReplacement = false;
    TabId m_replacing = NoTab;
    TabId m_replacement = NoTab;
    quint64 m_request = 0;
    QString m_question;
    QString m_round;
    // While the window should be closed: the tab whose page is being asked.
    TabId m_asked = NoTab;
};

} // namespace wakaba
