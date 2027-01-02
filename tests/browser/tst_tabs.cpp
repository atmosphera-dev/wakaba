// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// Tabs, popups and the address field, in the real window with real pages.

#include "browserfortests.h"
#include "windowfortests.h"

#include "livepage.h"
#include "pageview.h"
#include "protocoltransport.h"
#include "rowview.h"
#include "sourcemodel.h"
#include "stylemodel.h"
#include "windowtabs.h"

#include <QJSValue>
#include <QQmlComponent>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTcpServer>

#include <memory>
#include <utility>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

// For a page that asks the engine hundreds of times. How long that takes is up to the engine
// and the machine; this only ends a test that hangs.
constexpr int hanging = 120000;

class TabWindow : public Browser
{
public:
    TabWindow(Engine &engine, const QUrl &address = {}) : Browser(engine, address, {1200, 700})
    {
        tabs = window->property("tabs").value<WindowTabs *>();
        if (!tabs)
            qFatal("The window has no tabs");
    }

    PageView *page() const { return window->property("view").value<PageView *>(); }
    LivePage *live() const { return window->property("livePage").value<LivePage *>(); }
    SourceModel *source() const
    {
        return live() ? qobject_cast<SourceModel *>(live()->sourceModel()) : nullptr;
    }
    QString title(int row) const
    {
        return tabs->index(row).data(TabListModel::TitleRole).toString();
    }
    TabId tab(int row) const { return tabs->index(row).data(TabListModel::IdRole).toLongLong(); }
    int activeRow() const { return tabs->rowOf(tabs->activeTab()); }

    // The active tab shows a page with this title, and its source is there.
    bool shows(const QString &title) const
    {
        return waitFor([&] {
            return page() && page()->title() == title && !page()->isLoading() && source()
                    && source()->rowCount() > 0;
        });
    }
    bool hasTabs(int count) const
    {
        return waitFor([&] { return tabs->rowCount() == count; });
    }

    QQuickItem *itemWith(const char *property, const QVariant &value) const
    {
        return find(window->contentItem(), [&](QQuickItem *item) {
            return item->isVisible() && item->property(property) == value;
        });
    }
    QQuickItem *field() const
    {
        return find(window->contentItem(), [](QQuickItem *item) {
            return item->isVisible() && item->inherits("QQuickTextField");
        });
    }
    QQuickItem *sourceList() const
    {
        return find(window->contentItem(),
                    [](QQuickItem *item) { return item->objectName() == "sourceLines"; });
    }
    // Exact row geometry, independent of which delegates happen to be visible.
    std::pair<int, int> topOfSource() const
    {
        QQuickItem *list = sourceList();
        const qreal top = list->property("contentY").toReal();
        auto *rows = list->findChild<RowView *>();
        const int row = rows ? rows->rowAt(top) : -1;
        return row >= 0 ? std::pair(row, qRound(top - rows->rowTop(row))) : std::pair(-1, 0);
    }
    // Wait for drawing to stop, not for the page alone to stop painting.
    bool drawingEnds() const
    {
        QSignalSpy pictures(window, &QQuickWindow::frameSwapped);
        return QTest::qWaitFor(
                [&] {
                    pictures.clear();
                    QTest::qWait(150);
                    return pictures.isEmpty();
                },
                patience);
    }
    QString fieldText() const { return field()->property("text").toString(); }

    void key(int key, Qt::KeyboardModifiers modifiers = {}) const
    {
        QTest::keyClick(window, Qt::Key(key), modifiers);
    }
    void type(const QString &text) const
    {
        key(Qt::Key_L, Qt::ControlModifier);
        for (const QChar letter : text)
            QTest::keyClick(window, letter.toLatin1());
    }
    void go(const QString &text) const
    {
        type(text);
        key(Qt::Key_Return);
    }
    void clickItem(const QQuickItem *item) const
    {
        // What has just appeared gets its place a moment later.
        QPointF place;
        const bool rests = QTest::qWaitFor([&] {
            QTest::qWait(50);
            const QPointF now = item->mapToScene(item->boundingRect().center());
            return std::exchange(place, now) == now;
        });
        QVERIFY(rests);
        QTest::mouseClick(window, Qt::LeftButton, {}, place.toPoint());
    }
    // Clicks at a place in the page. It takes no clicks before it was painted, and then it
    // also notices the mouse.
    void click(const QPointF &place, Qt::MouseButton button = Qt::LeftButton,
               Qt::KeyboardModifiers modifiers = {}) const
    {
        const QPoint point = page()->mapToScene(place).toPoint();
        QVERIFY(waitFor([&] {
            QTest::mouseMove(window, point + QPoint(1, 0));
            QTest::mouseMove(window, point);
            QTest::qWait(50);
            return live() && live()->pointedNode() != 0;
        }));
        QTest::mouseClick(window, button, modifiers, point);
    }

    WindowTabs *tabs = nullptr;

private:
    // Says what is there instead when it was in vain.
    template <typename Condition>
    bool waitFor(Condition condition) const
    {
        if (QTest::qWaitFor(condition, patience))
            return true;
        for (int row = 0; row < tabs->rowCount(); ++row)
            qInfo() << "Tab" << row << title(row) << (row == activeRow() ? "active" : "")
                    << tabs->index(row).data(TabListModel::LoadingRole).toBool();
        if (page())
            qInfo() << "Shown" << page()->shownAddress() << "own page" << page()->isOwnPage()
                    << "message" << page()->isEngineMessage() << "popup blocked"
                    << tabs->isPopupBlocked() << "source" << (source() ? source()->rowCount() : -1);
        return false;
    }

    template <typename Condition>
    static QQuickItem *find(QQuickItem *item, Condition condition)
    {
        if (condition(item))
            return item;
        for (QQuickItem *child : item->childItems()) {
            if (QQuickItem *found = find(child, condition))
                return found;
        }
        return nullptr;
    }
};

// Places in popups.html.
constexpr QPointF linkPlace(20, 10);
constexpr QPointF newTabPlace(20, 60);
constexpr QPointF windowPlace(100, 120);
constexpr QPointF manyPlace(100, 170);
constexpr QPointF emptyPlace(100, 220);
constexpr QPointF loopPlace(100, 270);

} // namespace

class TestTabs : public QObject
{
    Q_OBJECT

public:
    explicit TestTabs(Engine &engine) : m_engine(engine) { }

private:
    Engine &m_engine;
    PageServer m_server;

    // A window with this page, ready to be used.
    std::unique_ptr<TabWindow> open(const QString &page, const QString &title)
    {
        auto browser = std::make_unique<TabWindow>(m_engine, m_server.address(page));
        return QTest::qWaitForWindowActive(browser->window) && browser->shows(title)
                ? std::move(browser)
                : nullptr;
    }
    std::unique_ptr<TabWindow> openEmpty()
    {
        auto browser = std::make_unique<TabWindow>(m_engine);
        return QTest::qWaitForWindowActive(browser->window) ? std::move(browser) : nullptr;
    }
    // The server without its scheme.
    QString typed(const QString &page) const { return m_server.address(page).toString().mid(7); }

private slots:
    void cleanup()
    {
        // Every page ends with its window. The engine keeps one process ready for the next.
        QTRY_VERIFY_WITH_TIMEOUT(pageProcesses().size() <= 1, patience);
    }

    void ownerAdmission()
    {
        const auto browser = openEmpty();
        QVERIFY(browser);
        QQmlComponent component(qmlEngine(browser->window), "Wakaba", "BrowsingOwner");
        const std::unique_ptr<QObject> owner(component.createWithInitialProperties({
                {u"context"_s, QVariant::fromValue<BrowsingContext *>(nullptr)},
        }));
        QVERIFY2(owner, qPrintable(component.errorString()));
        QCOMPARE(owner->property("admittedContext").value<BrowsingContext *>(), nullptr);
        const auto context = browser->window->property("context").value<BrowsingContext *>();
        QVERIFY(context);
        QVERIFY(owner->setProperty("context", QVariant::fromValue(context)));
        QTRY_COMPARE(owner->property("admittedContext").value<BrowsingContext *>(), context);
        QVERIFY(!owner->property("shown").toBool());
        QVERIFY(owner->setProperty("context", QVariant::fromValue<BrowsingContext *>(nullptr)));
        QCOMPARE(owner->property("admittedContext").value<BrowsingContext *>(), nullptr);
    }

    void ownerKeepsItsPages()
    {
        const auto browser = open(u"volcano.html"_s, u"Volcanoes"_s);
        QVERIFY(browser);
        auto *surface = browser->window->findChild<QQuickItem *>(u"browsingView"_s);
        auto *owner = qobject_cast<QQuickItem *>(shownOwner(browser->window));
        QVERIFY(surface && owner);
        auto *windowView =
                qobject_cast<QQuickItem *>(surface->property("surface").value<QObject *>());
        QVERIFY(windowView);
        const QPointer<PageView> page = browser->page();
        const QPointer<LivePage> live = browser->live();
        browser->type(u"unfinished address"_s);
        const QString draft = browser->fieldText();
        auto *engine = qmlEngine(surface);
        QJSValue wired = engine->newQObject(surface);
        wired.setProperty(u"owner"_s, QJSValue(QJSValue::NullValue));
        QVERIFY(!owner->property("shown").toBool());
        QVERIFY(!page->hasActiveFocus());
        QCOMPARE(windowView->property("sourceModel").value<QObject *>(), nullptr);
        wired.setProperty(u"owner"_s, engine->newQObject(owner));
        QTRY_VERIFY(owner->property("shown").toBool());
        QCOMPARE(browser->page(), page.data());
        QCOMPARE(browser->live(), live.data());
        QCOMPARE(browser->tabs->rowCount(), 1);
        QCOMPARE(browser->fieldText(), draft);
        QVERIFY(browser->shows(u"Volcanoes"_s));
    }

    void newTab()
    {
        const auto browser = openEmpty();
        QVERIFY(browser);
        QCOMPARE(browser->tabs->rowCount(), 1);
        QCOMPARE(browser->title(0), u"New tab"_s);
        QVERIFY(browser->field()->hasActiveFocus());
        QVERIFY(browser->itemWith("title", u"No page yet"_s));
        QVERIFY(browser->itemWith("title", u"No profile"_s));

        // One part of a server's name, a port and a path: http first.
        browser->go(typed(u"volcano.html"_s));
        QVERIFY(browser->shows(u"Volcanoes"_s));
        QCOMPARE(browser->title(0), u"Volcanoes"_s);
        QCOMPARE(browser->fieldText(), m_server.address(u"volcano.html"_s).toString());
        QVERIFY(browser->page()->hasActiveFocus());
        QVERIFY(!browser->itemWith("title", u"No page yet"_s));

        browser->key(Qt::Key_T, Qt::ControlModifier);
        QCOMPARE(browser->tabs->rowCount(), 2);
        QCOMPARE(browser->activeRow(), 1);
        QVERIFY(browser->field()->hasActiveFocus());
        QCOMPARE(browser->fieldText(), QString());
        QVERIFY(browser->itemWith("title", u"No page yet"_s));
    }

    // They reach Wakaba although the page has the keyboard.
    void shortcuts()
    {
        const auto browser = open(u"volcano.html"_s, u"Volcanoes"_s);
        QVERIFY(browser);
        const auto first = browser->tab(0);
        browser->key(Qt::Key_T, Qt::ControlModifier);
        browser->go(typed(u"strict.html"_s));
        QVERIFY(browser->shows(u"Strict"_s));
        browser->key(Qt::Key_Tab, Qt::ControlModifier);
        QCOMPARE(browser->activeRow(), 0);
        QVERIFY(browser->page()->hasActiveFocus());
        browser->key(Qt::Key_Backtab, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(browser->activeRow(), 1);
        browser->key(Qt::Key_Tab, Qt::ControlModifier);

        browser->go(typed(u"strict.html"_s));
        QVERIFY(browser->shows(u"Strict"_s));
        browser->key(Qt::Key_Left, Qt::AltModifier);
        QVERIFY(browser->shows(u"Volcanoes"_s));
        browser->key(Qt::Key_Right, Qt::AltModifier);
        QVERIFY(browser->shows(u"Strict"_s));
        for (const auto &[key, modifiers] :
             {std::pair(Qt::Key_F5, Qt::KeyboardModifiers()),
              std::pair(Qt::Key_R, Qt::KeyboardModifiers(Qt::ControlModifier))}) {
            QSignalSpy arrived(browser->page(), &PageView::arrived);
            browser->key(key, modifiers);
            QTRY_COMPARE_WITH_TIMEOUT(arrived.count(), 1, patience);
        }

        browser->key(Qt::Key_L, Qt::ControlModifier);
        QVERIFY(browser->field()->hasActiveFocus());
        QCOMPARE(browser->field()->property("selectedText").toString(), browser->fieldText());
        browser->key(Qt::Key_Escape);
        QVERIFY(browser->page()->hasActiveFocus());

        browser->key(Qt::Key_W, Qt::ControlModifier);
        QVERIFY(browser->hasTabs(1));
        QVERIFY(browser->tab(0) != first);
        // The window doesn't go with its last tab.
        const auto last = browser->tab(0);
        browser->key(Qt::Key_W, Qt::ControlModifier);
        QTRY_VERIFY(browser->tabs->rowOf(last) < 0);
        QCOMPARE(browser->tabs->rowCount(), 1);
        QCOMPARE(browser->title(0), u"New tab"_s);
        QVERIFY(browser->window->isVisible());
    }

    // Every tab has its own source, changes and address, and only one is painted.
    void tabsKeepWhatIsTheirs()
    {
        const auto browser = open(u"long.html"_s, u"Long"_s);
        QVERIFY(browser);
        QQuickItem *list = browser->sourceList();
        QVERIFY(list);
        const SourceModel *longPage = browser->source();
        QTRY_VERIFY(list->property("contentHeight").toReal() > list->height() + 300);
        list->setProperty("contentY", 240);
        const auto place = browser->topOfSource();
        QVERIFY(place.first > 0);
        browser->type(u"half an addr"_s);

        browser->key(Qt::Key_T, Qt::ControlModifier);
        QCOMPARE(browser->fieldText(), QString());
        browser->go(typed(u"animation.html"_s));
        QTRY_VERIFY_WITH_TIMEOUT(browser->source() && browser->source()->rowCount() > 5, patience);
        QVERIFY(browser->source() != longPage);

        browser->resize({1440, 900});
        QTRY_COMPARE(browser->window->width(), 1440);
        browser->tabs->choose(browser->tab(0));
        QCOMPARE(browser->source(), longPage);
        QCOMPARE(browser->fieldText(), u"half an addr"_s);
        QCOMPARE(browser->topOfSource(), place);

        // The animation goes on in its hidden tab. Nothing of it reaches the window. Only the
        // sign that the tab is loading moves, until it has loaded.
        QTRY_VERIFY_WITH_TIMEOUT(!browser->tabs->index(1).data(TabListModel::LoadingRole).toBool(),
                                 patience);
        for (int round = 1; round <= 100; ++round) {
            browser->tabs->choose(browser->tab(1));
            QTest::qWait(50);
            browser->tabs->choose(browser->tab(0));
            QCOMPARE(browser->source(), longPage);
            QCOMPARE(browser->topOfSource(), place);
            QVERIFY2(browser->drawingEnds(), qPrintable(u"switch %1 kept drawing"_s.arg(round)));
            qInfo("tab switch %d/100: window drawing ended", round);
        }
    }

    void lateCssAnswerStaysInItsTab()
    {
        const auto browser = open(u"insisting.html"_s, u"Insisting"_s);
        QVERIFY(browser);
        browser->click({100, 35});
        auto *hidden = qobject_cast<StyleModel *>(browser->live()->stylesModel());
        QVERIFY(hidden);
        QTRY_COMPARE(hidden->label(), u"h1"_s);
        QCOMPARE(hidden->data(hidden->index(0), StyleModel::NumberRole).toInt(), 30);

        browser->tabs->add();
        browser->go(typed(u"strict.html"_s));
        QVERIFY(browser->shows(u"Strict"_s));
        browser->click({100, 35});
        auto *shown = qobject_cast<StyleModel *>(browser->live()->stylesModel());
        QVERIFY(shown && shown != hidden);
        QTRY_COMPARE(shown->label(), u"h1"_s);
        QTRY_VERIFY(browser->itemWith("label", u"Drag font size"_s));
        QCOMPARE(shown->data(shown->index(0), StyleModel::NumberRole).toInt(), 48);

        browser->tabs->choose(browser->tab(0));
        // The optimistic edit is synchronous; the engine's refusal arrives later.
        hidden->setNumber(0, 58);
        QCOMPARE(hidden->data(hidden->index(0), StyleModel::NumberRole).toInt(), 58);
        browser->tabs->choose(browser->tab(1));
        QCOMPARE(hidden->data(hidden->index(0), StyleModel::NumberRole).toInt(), 58);
        QTRY_COMPARE(hidden->data(hidden->index(0), StyleModel::NumberRole).toInt(), 30);
        // The first computed answer returns the number. A second confirms that
        // it is a lasting mismatch rather than a transition toward the wish.
        QTRY_VERIFY(hidden->data(hidden->index(0), StyleModel::InsistsRole).toBool());
        QCOMPARE(hidden->data(hidden->index(0), StyleModel::NumberRole).toInt(), 30);
        QCOMPARE(browser->live()->stylesModel(), shown);
        QCOMPARE(shown->data(shown->index(0), StyleModel::NumberRole).toInt(), 48);
        QQuickItem *number = browser->itemWith("label", u"Drag font size"_s);
        QVERIFY(number);
        QCOMPARE(number->property("value").toDouble(), 48.0);
        QVERIFY(!browser->itemWith("text", u"This page insists on its own value"_s));

        browser->tabs->choose(browser->tab(0));
        QCOMPARE(browser->live()->stylesModel(), hidden);
        QTRY_VERIFY(number = browser->itemWith("label", u"Drag font size"_s));
        QCOMPARE(number->property("value").toDouble(), 30.0);
        QTRY_VERIFY(browser->itemWith("text", u"This page insists on its own value"_s));
    }

    void draggingChangesOneTabOnly()
    {
        const auto browser = open(u"volcano.html"_s, u"Volcanoes"_s);
        QVERIFY(browser);
        browser->key(Qt::Key_T, Qt::ControlModifier);
        browser->go(typed(u"volcano.html"_s));
        QVERIFY(browser->shows(u"Volcanoes"_s));
        const auto changed = [&] {
            for (int row = 0; row < browser->source()->rowCount(); ++row) {
                if (browser->source()->index(row).data(SourceModel::ChangedRole).toBool())
                    return true;
            }
            return false;
        };

        QQuickItem *number = nullptr;
        const QPoint heading = browser->page()->mapToScene(QPointF(80, 40)).toPoint();
        QTRY_VERIFY_WITH_TIMEOUT((QTest::mouseMove(browser->window, heading),
                                  QTest::mouseMove(browser->window, heading + QPoint(1, 0)),
                                  QTest::qWait(50),
                                  number = browser->itemWith("label", u"Drag font size"_s)),
                                 patience);
        QTest::qWait(500);
        const QPoint place = number->mapToScene(number->boundingRect().center()).toPoint();
        QTest::mousePress(browser->window, Qt::LeftButton, {}, place);
        for (int step = 1; step <= 20; ++step)
            QTest::mouseMove(browser->window, place + QPoint(step, 0));
        QTest::mouseRelease(browser->window, Qt::LeftButton, {}, place + QPoint(20, 0));
        QTRY_VERIFY(changed());

        browser->tabs->choose(browser->tab(0));
        QTest::qWait(500);
        QVERIFY(!changed());
        browser->tabs->choose(browser->tab(1));
        QVERIFY(changed());
    }

    void linksInNewTabs()
    {
        const auto browser = open(u"popups.html"_s, u"Popups"_s);
        QVERIFY(browser);
        browser->click(linkPlace, Qt::LeftButton, Qt::ControlModifier);
        QVERIFY(browser->hasTabs(2));
        browser->click(linkPlace, Qt::MiddleButton);
        QVERIFY(browser->hasTabs(3));
        QCOMPARE(browser->activeRow(), 0);
        QCOMPARE(browser->title(0), u"Popups"_s);
        // They are there before the kid looks at them.
        QTRY_COMPARE_WITH_TIMEOUT(m_server.requests().filter(u"/cookies.html"_s).count(), 2,
                                  patience);

        browser->click(newTabPlace);
        QVERIFY(browser->hasTabs(4));
        QCOMPARE(browser->activeRow(), 3);
        QTRY_COMPARE_WITH_TIMEOUT(browser->fieldText(),
                                  m_server.address(u"cookies.html?blank"_s).toString(), patience);
        QTRY_VERIFY_WITH_TIMEOUT(browser->source() && browser->source()->rowCount() > 0, patience);
    }

    // As for signing in: the two pages can talk, and closing leads back.
    void linkedWindow()
    {
        const auto browser = open(u"popups.html"_s, u"Popups"_s);
        QVERIFY(browser);
        browser->tabs->add();
        browser->tabs->choose(browser->tab(0));
        browser->click(windowPlace);
        QVERIFY(browser->hasTabs(3));
        QCOMPARE(browser->activeRow(), 1);
        QVERIFY(browser->shows(u"Opened"_s));
        QTRY_COMPARE_WITH_TIMEOUT(browser->title(0), u"Heard the opened page"_s, patience);
        browser->click({100, 40});
        QVERIFY(browser->hasTabs(2));
        QCOMPARE(browser->activeRow(), 0);
    }

    void emptyWindowThatIsWrittenInto()
    {
        const auto browser = open(u"popups.html"_s, u"Popups"_s);
        QVERIFY(browser);
        browser->click(emptyPlace);
        QVERIFY(browser->hasTabs(2));
        QVERIFY(browser->shows(u"Written"_s));
        browser->go(typed(u"strict.html"_s));
        QVERIFY(browser->shows(u"Strict"_s));
    }

    // One click opens one page, however hard the page tries.
    void manyPopups_data()
    {
        QTest::addColumn<QPointF>("place");
        QTest::newRow("at once") << manyPlace;
        QTest::newRow("one after the other") << loopPlace;
    }
    void manyPopups()
    {
        QFETCH(QPointF, place);
        const auto browser = open(u"popups.html"_s, u"Popups"_s);
        QVERIFY(browser);
        browser->click(place);
        QVERIFY(browser->hasTabs(2));
        QTest::qWait(1000);
        QCOMPARE(browser->tabs->rowCount(), 2);
        browser->tabs->choose(browser->tab(0));
        QVERIFY(browser->tabs->isPopupBlocked());
    }

    void blockedPopup()
    {
        m_server.clear();
        const auto browser =
                std::make_unique<TabWindow>(m_engine, m_server.address(u"popups.html?loop"_s));
        const QString notice = u"This site tried to open another page"_s;
        QTRY_VERIFY_WITH_TIMEOUT(browser->itemWith("text", notice), hanging);
        QTRY_COMPARE_WITH_TIMEOUT(m_server.said().count(u"tried"_s), 1, hanging);
        QCOMPARE(browser->tabs->rowCount(), 1);
        QVERIFY(browser->page()->isVisible());

        browser->clickItem(browser->itemWith("text", u"Open"_s));
        QVERIFY(browser->hasTabs(2));
        QVERIFY(browser->shows(u"Opened"_s));
        QCOMPARE(browser->fieldText(), m_server.address(u"opened.html?0"_s).toString());
        QVERIFY(!browser->itemWith("text", notice));
        browser->tabs->choose(browser->tab(0));
        QVERIFY(!browser->itemWith("text", notice));

        browser->key(Qt::Key_F5);
        QTRY_VERIFY_WITH_TIMEOUT(browser->itemWith("text", notice), hanging);
        browser->clickItem(browser->itemWith("label", u"Dismiss"_s));
        QTRY_VERIFY(!browser->itemWith("text", notice));
        // However long the page goes on trying.
        QTRY_COMPARE_WITH_TIMEOUT(m_server.said().count(u"tried"_s), 2, hanging);
        QVERIFY(!browser->itemWith("text", notice));
        QCOMPARE(browser->tabs->rowCount(), 2);
    }

    void pageThatClosesItself()
    {
        const auto browser = open(u"closing.html"_s, u"Closing"_s);
        QVERIFY(browser);
        browser->tabs->add();
        browser->tabs->choose(browser->tab(0));
        browser->click({60, 40});
        browser->key(Qt::Key_C);
        QVERIFY(browser->hasTabs(1));
        QVERIFY(browser->window->isVisible());
        QCOMPARE(browser->title(0), u"New tab"_s);
    }

    // Pages and passwords are in the memory, which the system would store after a crash.
    void memoryIsNotStoredAfterACrash()
    {
        const auto browser = open(u"volcano.html"_s, u"Volcanoes"_s);
        QVERIFY(browser);
        QList<pid_t> processes = pageProcesses();
        QVERIFY(!processes.isEmpty());
        processes << getpid();
        for (const pid_t process : processes) {
            QFile limits(u"/proc/%1/limits"_s.arg(process));
            QVERIFY(limits.open(QIODevice::ReadOnly));
            // The soft limit and the hard one.
            static const QRegularExpression none(u"Max core file size +0 +0 "_s);
            const QString text = QString::fromLatin1(limits.readAll());
            QVERIFY2(none.match(text).hasMatch(), qPrintable(text));
        }
    }

    void crashOfOneTab()
    {
        const auto browser = open(u"volcano.html"_s, u"Volcanoes"_s);
        QVERIFY(browser);
        browser->tabs->add();
        // Another site, so that it has a process of its own.
        QUrl other = m_server.address(u"strict.html"_s);
        other.setHost(u"localhost"_s);
        browser->go(other.toString());
        QVERIFY(browser->shows(u"Strict"_s));
        browser->page()->transport()->send(R"({"id": 1000000, "method": "Page.crash"})");
        QTRY_VERIFY_WITH_TIMEOUT(browser->page()->isOwnPage(), patience);
        browser->tabs->choose(browser->tab(0));
        QCOMPARE(browser->page()->title(), u"Volcanoes"_s);
        QVERIFY(!browser->page()->isOwnPage());
        QSignalSpy arrived(browser->page(), &PageView::arrived);
        browser->key(Qt::Key_F5);
        QTRY_COMPARE_WITH_TIMEOUT(arrived.count(), 1, patience);
        QVERIFY(browser->shows(u"Volcanoes"_s));
    }

    void otherScheme_data()
    {
        QTest::addColumn<QString>("path");
        QTest::newRow("path") << u"/volcano.html"_s;
        QTest::newRow("no path") << QString();
    }
    void otherScheme()
    {
        QFETCH(QString, path);
        const auto browser = openEmpty();
        QVERIFY(browser);
        // As for a name with a dot: https first, and only http is spoken there.
        QUrl http = m_server.address({});
        http.setPath(path);
        QUrl https = http;
        https.setScheme(u"https"_s);
        browser->page()->open(https, http);
        QVERIFY(browser->shows(u"Volcanoes"_s));
        QCOMPARE(browser->fieldText(), http.toString() + (path.isEmpty() ? u"/"_s : QString()));
        QVERIFY(!browser->page()->isOwnPage());
        QVERIFY(!browser->page()->canGoBack());

        // Nobody is there at all.
        int port = 0;
        {
            QTcpServer closed;
            QVERIFY(closed.listen(QHostAddress::LocalHost));
            port = closed.serverPort();
        }
        browser->go(u"127.0.0.1:%1"_s.arg(port));
        QTRY_VERIFY_WITH_TIMEOUT(browser->page()->isOwnPage(), patience);
        QTRY_COMPARE(browser->page()->title(), u"No answer"_s);
        // Both were tried, and for the history it was one visit.
        QTRY_VERIFY(browser->page()->canGoBack());
        browser->key(Qt::Key_Left, Qt::AltModifier);
        QVERIFY(browser->shows(u"Volcanoes"_s));
    }

    // The engine goes there and says that nobody answers. For Qt it is no address at all.
    void nameThatQtRefuses_data()
    {
        QTest::addColumn<QString>("script");
        QTest::newRow("link") << u"const link = document.createElement('a'); link.href = '%1';"
                                 "document.body.append(link); link.click()"_s;
        QTest::newRow("script") << u"location = '%1'"_s;
    }
    void nameThatQtRefuses()
    {
        QFETCH(QString, script);
        const auto browser = open(u"volcano.html"_s, u"Volcanoes"_s);
        QVERIFY(browser);
        const QString there = u"http://a!b.localhost/"_s;
        QVERIFY(!QUrl(there).isValid());
        run(browser->page(), script.arg(there));
        QTRY_VERIFY_WITH_TIMEOUT(
                !browser->page()->isLoading() && browser->page()->isEngineMessage(), patience);
        QCOMPARE(browser->page()->title(), u"a!b.localhost"_s);
        browser->page()->reload();
        QTRY_VERIFY_WITH_TIMEOUT(
                !browser->page()->isLoading() && browser->page()->isEngineMessage(), patience);
        // And everything goes on.
        browser->key(Qt::Key_Left, Qt::AltModifier);
        QVERIFY(browser->shows(u"Volcanoes"_s));
        browser->go(typed(u"strict.html"_s));
        QVERIFY(browser->shows(u"Strict"_s));
    }

    void redirectLoop()
    {
        const auto browser = openEmpty();
        QVERIFY(browser);
        browser->go(typed(u"circle"_s));
        QTRY_VERIFY_WITH_TIMEOUT(
                !browser->page()->isLoading() && browser->page()->isEngineMessage(), patience);
        QVERIFY(m_server.requests().filter(u"/circle"_s).count() < 60);
        browser->go(typed(u"volcano.html"_s));
        QVERIFY(browser->shows(u"Volcanoes"_s));
    }

    void typingWhileThePageGoesElsewhere()
    {
        const auto browser = open(u"volcano.html"_s, u"Volcanoes"_s);
        QVERIFY(browser);
        browser->type(u"moon"_s);
        browser->page()->open(m_server.address(u"strict.html"_s));
        QVERIFY(browser->shows(u"Strict"_s));
        QCOMPARE(browser->fieldText(), u"moon"_s);
        QVERIFY(browser->field()->hasActiveFocus());
        browser->key(Qt::Key_Escape);
        QCOMPARE(browser->fieldText(), m_server.address(u"strict.html"_s).toString());

        browser->go(u"not an address"_s);
        QTRY_VERIFY_WITH_TIMEOUT(browser->page()->isOwnPage(), patience);
        QCOMPARE(browser->fieldText(), u"not an address"_s);
    }

    // A server that takes the call and never says anything.
    void stopping()
    {
        QTcpServer silent;
        QVERIFY(silent.listen(QHostAddress::LocalHost));
        const QString address = u"127.0.0.1:%1"_s.arg(silent.serverPort());
        const auto browser = open(u"volcano.html"_s, u"Volcanoes"_s);
        QVERIFY(browser);
        browser->go(address);
        QTRY_VERIFY(browser->page()->isLoading());
        QTRY_VERIFY(browser->itemWith("label", u"Stop"_s));
        browser->clickItem(browser->itemWith("label", u"Stop"_s));
        QTRY_VERIFY(!browser->page()->isLoading());
        QCOMPARE(browser->fieldText(), m_server.address(u"volcano.html"_s).toString());
        QCOMPARE(browser->page()->title(), u"Volcanoes"_s);

        browser->go(address);
        QTRY_VERIFY(browser->page()->isLoading());
        browser->key(Qt::Key_Escape);
        QTRY_VERIFY(!browser->page()->isLoading());

        // In a new tab nothing was there before.
        browser->tabs->add();
        browser->go(address);
        QTRY_VERIFY(browser->page()->isLoading());
        browser->key(Qt::Key_Escape);
        QTRY_VERIFY(!browser->page()->isLoading());
        QTRY_VERIFY(browser->page()->isEmpty());
        QVERIFY(browser->itemWith("title", u"No page yet"_s));
        browser->go(typed(u"strict.html"_s));
        QVERIFY(browser->shows(u"Strict"_s));
    }

    // cleanup() looks for what is left.
    void openingAndClosingAtRandom()
    {
        const auto browser = open(u"volcano.html"_s, u"Volcanoes"_s);
        QVERIFY(browser);
        const quint32 seed = QRandomGenerator::global()->generate();
        QRandomGenerator random(seed);
        qInfo("Seed %u", seed);
        const QStringList pages{u"volcano.html"_s, u"strict.html"_s, u"animation.html"_s,
                                u"long.html"_s, u"popups.html?loop"_s};
        int opened = 1;
        while (opened < 20 || browser->tabs->rowCount() > 1) {
            const int count = browser->tabs->rowCount();
            if (opened < 20 && (count < 2 || random.bounded(3) > 0)) {
                browser->tabs->add();
                browser->page()->open(
                        m_server.address(pages.at(random.bounded(int(pages.size())))));
                ++opened;
            } else {
                browser->tabs->requestClose(browser->tab(random.bounded(count)));
                if (opened == 20)
                    QVERIFY(QTest::qWaitFor([&] { return browser->tabs->rowCount() < count; },
                                            patience));
            }
            QTest::qWait(random.bounded(200));
        }
    }
};

WAKABA_BROWSER_TEST_MAIN(TestTabs)
#include "tst_tabs.moc"
