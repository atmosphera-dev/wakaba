// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "livepage.h"

#include "fakepage.h"
#include "scriptedpage.h"

#include <QJsonArray>
#include <QSignalSpy>
#include <QTest>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>

using namespace wakaba;
using namespace Qt::StringLiterals;

// The page is scripted: its elements have their node id as object id and as number.
class TestLivePage : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<ScriptedPage> m_browser;
    std::unique_ptr<FakePage> m_html;
    std::unique_ptr<LivePage> m_page;
    int m_middle = 0;
    int m_place = 0;
    double m_clockStart = 0;

    // In milliseconds of the page's clock.
    double pageTime() const
    {
        const std::chrono::duration<double, std::milli> now =
                std::chrono::steady_clock::now().time_since_epoch();
        return now.count() - m_clockStart;
    }

    struct Report
    {
        int element = 0;
        bool byMouse = true;
        // The page may round by less than one. Just now if it isn't given.
        std::optional<double> pointedAt = {};
        QPointF scroll = {};
        QString background = u"rgb(255, 255, 255)"_s;
        bool seen = true;
    };
    void report(const Report &report)
    {
        const QJsonObject payload{
                {u"element"_s, report.element},
                {u"byMouse"_s, report.byMouse},
                {u"pointedAt"_s, report.pointedAt.value_or(pageTime() + 1)},
                {u"seen"_s, report.seen},
                {u"box"_s, report.seen ? QJsonArray{40, 40, 600, 120} : QJsonArray{0, 0, 0, 0}},
                {u"scroll"_s, QJsonArray{report.scroll.x(), report.scroll.y()}},
                {u"view"_s, QJsonArray{800, 600}},
                {u"page"_s, QJsonArray{800, 3000}},
                {u"pixelRatio"_s, 1},
                {u"background"_s, report.background},
        };
        m_browser->event(
                u"Runtime.bindingCalled"_s,
                {{u"name"_s, u"wakabaReport"_s},
                 {u"payload"_s,
                  QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact))},
                 {u"executionContextId"_s, 9}});
    }
    void settle() { m_browser->answerAll(); }
    // The node ids the page was asked to run this function of the private world on.
    QList<int> calls(const QString &function) const
    {
        QList<int> nodes;
        for (const QJsonObject &params : m_browser->sentParams(u"Runtime.callFunctionOn"_s)) {
            if (params.value("functionDeclaration"_L1).toString().contains(function))
                nodes.append(params.value("objectId"_L1).toString().toInt());
        }
        return nodes;
    }
    // The page points at the node that it was told last, or at the element around it.
    void confirm(int nodeId, int element = 0)
    {
        for (const QJsonObject &params : m_browser->sentParams(u"Runtime.callFunctionOn"_s)) {
            if (params.value("functionDeclaration"_L1).toString().contains("wakaba.watch"_L1)
                && params.value("objectId"_L1).toString().toInt() == nodeId) {
                m_confirmed = params["arguments"_L1][0]["value"_L1].toDouble();
            }
        }
        report({.element = element ? element : nodeId, .byMouse = false, .pointedAt = m_confirmed});
    }
    double m_confirmed = 0;
    int rows() const { return m_page->sourceModel()->rowCount(); }

private slots:
    void init()
    {
        m_html = std::make_unique<FakePage>(
                u"<html><head></head><body><h1>One</h1><p>Two</p><svg><path/></svg></body></html>"_s);
        m_browser = std::make_unique<ScriptedPage>();
        const auto objectWithId = [](const QString &key, int nodeId) {
            return ScriptedPage::Answer{
                    {{key, QJsonObject{{u"objectId"_s, QString::number(nodeId)}}}}};
        };
        m_browser->scripts = {
                {u"DOM.getDocument"_s,
                 [this](const QJsonObject &) { return ScriptedPage::Answer{m_html->document()}; }},
                {u"DOM.resolveNode"_s,
                 [=](const QJsonObject &params) {
                     return objectWithId(u"object"_s, params.value("nodeId"_L1).toInt());
                 }},
                {u"DOM.requestNode"_s,
                 [](const QJsonObject &params) {
                     return ScriptedPage::Answer{
                             {{u"nodeId"_s, params.value("objectId"_L1).toString().toInt()}}};
                 }},
                {u"Runtime.evaluate"_s,
                 [=, this](const QJsonObject &params) {
                     const QString expression = params.value("expression"_L1).toString();
                     const int element = expression == "wakaba.middle()"_L1 ? m_middle
                             : expression.startsWith("wakaba.at"_L1)
                             ? m_place
                             : expression.section(u'(', 1).chopped(1).toInt();
                     return element ? objectWithId(u"result"_s, element) : ScriptedPage::Answer();
                 }},
                {u"Performance.getMetrics"_s,
                 [this](const QJsonObject &) {
                     return ScriptedPage::Answer{
                             {{u"metrics"_s,
                               QJsonArray{QJsonObject{{u"name"_s, u"NavigationStart"_s},
                                                      {u"value"_s, m_clockStart / 1000}}}}}};
                 }},
                {u"DOM.describeNode"_s,
                 [](const QJsonObject &params) {
                     const QJsonObject node{{u"backendNodeId"_s, params.value("nodeId"_L1)},
                                            {u"localName"_s, u"element"_s}};
                     return ScriptedPage::Answer{{{u"node"_s, node}}};
                 }},
                {u"CSS.getComputedStyleForNode"_s,
                 [](const QJsonObject &) {
                     const auto style = [](const QString &name, const QString &value) {
                         return QJsonObject{{u"name"_s, name}, {u"value"_s, value}};
                     };
                     return ScriptedPage::Answer{
                             {{u"computedStyle"_s,
                               QJsonArray{style(u"font-size"_s, u"48px"_s),
                                          style(u"color"_s, u"rgb(38, 54, 83)"_s)}}}};
                 }},
                {u"Runtime.callFunctionOn"_s,
                 [](const QJsonObject &) {
                     return ScriptedPage::Answer{{{u"result"_s, QJsonObject{{u"value"_s, 0.25}}}}};
                 }},
        };
        m_clockStart = 0;
        m_clockStart = pageTime() - 5000;
        m_page = std::make_unique<LivePage>(m_browser.get());
        m_page->start();
        settle();
        report({});
        settle();
    }

    void cleanup()
    {
        m_page.reset();
        m_browser.reset();
        m_html.reset();
    }

    void sourceFollowsTheTree()
    {
        // The head, <body>, <h1>, <p>, the picture and </body>.
        QCOMPARE(rows(), 6);
        m_browser->event(u"DOM.childNodeRemoved"_s,
                         {{u"parentNodeId"_s, m_html->find(u"body"_s)},
                          {u"nodeId"_s, m_html->find(u"p"_s)}});
        QCOMPARE(rows(), 5);
    }

    void glimpseFollowsThePage()
    {
        QCOMPARE(m_page->glimpse(), u"<h1>One</h1>"_s);
        QSignalSpy changed(m_page.get(), &LivePage::glimpseChanged);
        m_browser->event(u"DOM.childNodeRemoved"_s,
                         {{u"parentNodeId"_s, m_html->find(u"body"_s)},
                          {u"nodeId"_s, m_html->find(u"h1"_s)}});
        QTRY_COMPARE(m_page->glimpse(), QString());
        QCOMPARE(changed.count(), 1);
    }

    void engineMessages()
    {
        // The next page is the engine's.
        const auto message = [this](const QJsonObject &) {
            QJsonObject document = m_html->document();
            QJsonObject root = document.value("root"_L1).toObject();
            root.insert(u"documentURL"_s, u"chrome-error://chromewebdata/"_s);
            document.insert(u"root"_s, root);
            return ScriptedPage::Answer{document};
        };
        m_browser->scripts.insert(u"DOM.getDocument"_s, message);
        m_browser->event(u"Runtime.executionContextsCleared"_s);
        m_browser->event(u"DOM.documentUpdated"_s);
        settle();
        QCOMPARE(rows(), 0);
        QCOMPARE(m_page->glimpse(), QString());
        // It stays, so it is shown like any page.
        m_page->setEngineMessageShown(true);
        settle();
        QCOMPARE(rows(), 6);
        m_page->setEngineMessageShown(false);
        QCOMPARE(rows(), 6);
    }

    void missingChildrenAreAskedFor()
    {
        m_browser->event(u"DOM.childNodeInserted"_s,
                         {{u"parentNodeId"_s, m_html->find(u"body"_s)},
                          {u"previousNodeId"_s, 0},
                          {u"node"_s,
                           QJsonObject{{u"nodeId"_s, 900},
                                       {u"nodeType"_s, 1},
                                       {u"nodeName"_s, u"DIV"_s},
                                       {u"localName"_s, u"div"_s},
                                       {u"childNodeCount"_s, 2}}}});
        const auto asked = m_browser->sentParams(u"DOM.requestChildNodes"_s);
        QCOMPARE(asked.size(), 1);
        QCOMPARE(asked.first().value("nodeId"_L1).toInt(), 900);
    }

    void pointingOnThePage()
    {
        const int heading = m_html->find(u"h1"_s);
        QSignalSpy reveal(m_page.get(), &LivePage::revealWanted);
        report({.element = heading});
        settle();
        QCOMPARE(m_page->pointedNode(), heading);
        QCOMPARE(m_page->pointedBox(), QRectF(40, 40, 600, 120));
        QCOMPARE(reveal.count(), 1);

        // Another element slipped under the mouse.
        report({.element = m_html->find(u"p"_s), .byMouse = false});
        settle();
        QCOMPARE(m_page->pointedNode(), m_html->find(u"p"_s));
        QCOMPARE(reveal.count(), 1);
    }

    void pointingInTheSource()
    {
        const int heading = m_html->find(u"h1"_s);
        const int paragraph = m_html->find(u"p"_s);
        QSignalSpy reveal(m_page.get(), &LivePage::revealWanted);
        QSignalSpy pointed(m_page.get(), &LivePage::pointedNodeChanged);
        m_page->pointFromSource(heading);
        // At once, before the page answers.
        QCOMPARE(m_page->pointedNode(), heading);
        m_page->pointFromSource(paragraph);
        settle();
        QCOMPARE(calls(u"wakaba.watch"_s), QList({heading, paragraph}));

        // The page confirms one after the other; the first must not come back.
        confirm(heading);
        settle();
        QCOMPARE(m_page->pointedNode(), paragraph);
        confirm(paragraph);
        settle();
        QCOMPARE(m_page->pointedNode(), paragraph);
        QCOMPARE(pointed.count(), 2);
        QCOMPARE(reveal.count(), 0);
        QVERIFY(m_browser->sentParams(u"DOM.scrollIntoViewIfNeeded"_s).isEmpty());

        // Then the mouse goes to the page.
        report({.element = heading});
        settle();
        QCOMPARE(m_page->pointedNode(), heading);
        QCOMPARE(reveal.count(), 1);
    }

    void elementThatCannotBeSeen()
    {
        const int heading = m_html->find(u"h1"_s);
        const int paragraph = m_html->find(u"p"_s);
        report({.element = heading});
        settle();
        QVERIFY(!m_page->isPointedHidden());
        QSignalSpy hidden(m_page.get(), &LivePage::pointedHiddenChanged);

        m_page->pointFromSource(paragraph);
        settle();
        // The page hasn't said anything about it yet.
        QVERIFY(!m_page->isPointedHidden());
        const double chosenAt = pageTime() + 1;
        report({.element = paragraph, .byMouse = false, .pointedAt = chosenAt, .seen = false});
        settle();
        QCOMPARE(m_page->pointedNode(), paragraph);
        QVERIFY(m_page->isPointedHidden());
        QCOMPARE(m_page->pointedBox(), QRectF());
        // The page shows it, for example because a menu opens.
        report({.element = paragraph, .byMouse = false, .pointedAt = chosenAt});
        QVERIFY(!m_page->isPointedHidden());
        QCOMPARE(m_page->pointedBox(), QRectF(40, 40, 600, 120));

        report({.element = paragraph, .byMouse = false, .pointedAt = chosenAt, .seen = false});
        QVERIFY(m_page->isPointedHidden());
        // The next one is not known to be hidden.
        m_page->pointFromSource(heading);
        QVERIFY(!m_page->isPointedHidden());
        QCOMPARE(hidden.count(), 4);
    }

    // The mouse only brushes the source. The page answers when it is back already.
    void quicklyBackToTheSameElement()
    {
        const int heading = m_html->find(u"h1"_s);
        const int paragraph = m_html->find(u"p"_s);
        report({.element = heading});
        settle();
        m_page->pointFromSource(paragraph);
        QCOMPARE(m_page->pointedNode(), paragraph);
        m_browser->answerAll();
        confirm(paragraph);
        report({.element = heading});
        settle();
        QCOMPARE(m_page->pointedNode(), heading);
    }

    void pointingAtTextMarksItsElement()
    {
        const int heading = m_html->find(u"h1"_s);
        const int text = m_html->findText(u"One"_s);
        m_page->pointFromSource(text);
        QCOMPARE(m_page->pointedNode(), 0);
        settle();
        confirm(text, heading);
        settle();
        QCOMPARE(m_page->pointedNode(), heading);
    }

    void clickInTheSourceScrollsThePage()
    {
        const int paragraph = m_html->find(u"p"_s);
        QSignalSpy follow(m_page.get(), &LivePage::followWanted);
        m_page->showOnPage(paragraph);
        settle();
        QCOMPARE(m_browser->sentParams(u"DOM.scrollIntoViewIfNeeded"_s),
                 QList<QJsonObject>({{{u"nodeId"_s, paragraph}}}));
        // The page moves because of the source, which stays where it is.
        m_middle = paragraph;
        report({.element = paragraph, .byMouse = false, .scroll = {0, 500}});
        settle();
        QCOMPARE(follow.count(), 0);
    }

    void showingAPlaceInTheSource()
    {
        const int heading = m_html->find(u"h1"_s);
        const int paragraph = m_html->find(u"p"_s);
        QSignalSpy show(m_page.get(), &LivePage::showWanted);
        m_place = heading;
        m_page->notePlace({30, 60});
        settle();
        QCOMPARE(m_browser->sentParams(u"Runtime.evaluate"_s)
                         .last()
                         .value("expression"_L1)
                         .toString(),
                 u"wakaba.at(30, 60)"_s);
        // Noting alone changes nothing. By now something else may be there.
        QCOMPARE(m_page->pointedNode(), 0);
        m_place = paragraph;
        m_page->showPlaceInSource();
        QCOMPARE(m_page->pointedNode(), heading);
        QCOMPARE(show.count(), 1);
        settle();
        QCOMPARE(calls(u"wakaba.watch"_s), QList({heading}));

        // Chosen before the page has said what is there.
        m_page->notePlace({30, 160});
        m_page->showPlaceInSource();
        QCOMPARE(show.count(), 1);
        settle();
        QCOMPARE(show.count(), 2);
        QCOMPARE(m_page->pointedNode(), paragraph);

        // Two places quickly after each other: only the last one counts.
        m_place = heading;
        m_page->notePlace({1, 1});
        m_page->notePlace({2, 2});
        m_page->showPlaceInSource();
        settle();
        QCOMPARE(show.count(), 3);

        // The page replaced the element meanwhile: what is there now is meant.
        m_page->notePlace({30, 60});
        settle();
        m_browser->event(u"DOM.childNodeRemoved"_s,
                         {{u"parentNodeId"_s, m_html->find(u"body"_s)}, {u"nodeId"_s, heading}});
        m_place = paragraph;
        m_page->showPlaceInSource();
        settle();
        QCOMPARE(show.count(), 4);
        QCOMPARE(m_page->pointedNode(), paragraph);

        // Nothing there, or the page is gone.
        m_place = 0;
        m_page->notePlace({30, 60});
        settle();
        m_page->showPlaceInSource();
        settle();
        m_browser->event(u"Runtime.executionContextsCleared"_s);
        m_page->showPlaceInSource();
        settle();
        QCOMPARE(show.count(), 4);
    }

    // The mouse was moved over the page, then the user chose something. The page tells about
    // the mouse only afterwards, or the answer which node that was comes only afterwards.
    void lateMouse_data()
    {
        QTest::addColumn<std::function<void()>>("choose");

        const auto styles = [this] { return qobject_cast<StyleModel *>(m_page->stylesModel()); };
        QTest::newRow("menu") << std::function<void()>([this] {
            m_place = m_html->find(u"h1"_s);
            m_page->showPlaceInSource();
        });
        QTest::newRow("mouse on a line") << std::function<void()>(
                [this] { m_page->pointFromSource(m_html->find(u"h1"_s)); });
        QTest::newRow("click on a line")
                << std::function<void()>([this] { m_page->showOnPage(m_html->find(u"h1"_s)); });
        QTest::newRow("press on a number") << std::function<void()>([=] { styles()->choose(); });
        QTest::newRow("number") << std::function<void()>([=] { styles()->setNumber(0, 60); });
        QTest::newRow("color") << std::function<void()>(
                [=] { styles()->setColor(1, u"#ff0000"_s); });
        QTest::newRow("undo") << std::function<void()>([=] {
            // Undoing is the choice here, but there has to be something to undo.
            QSignalBlocker changeIsNoChoice(styles());
            styles()->setNumber(0, 60);
            changeIsNoChoice.unblock();
            styles()->undo(0);
        });
    }

    void lateMouse()
    {
        QFETCH(std::function<void()>, choose);
        const int heading = m_html->find(u"h1"_s);
        const int paragraph = m_html->find(u"p"_s);
        const int picture = m_html->find(u"svg"_s);
        // For the menu; the others don't care.
        m_place = heading;
        m_page->notePlace({30, 60});
        report({.element = heading});
        settle();
        QCOMPARE(m_page->pointedNode(), heading);
        const int styleRows = m_page->stylesModel()->rowCount();
        QVERIFY(styleRows > 1);

        // Which node this one is stays open for now.
        report({.element = paragraph});
        const double before = pageTime();
        QTest::qSleep(2);
        choose();
        QCOMPARE(m_page->pointedNode(), heading);

        // From now on it is this one, whatever arrives.
        QList<int> others;
        const auto watch = [&] {
            if (m_page->pointedNode() != heading)
                others.append(m_page->pointedNode());
        };
        connect(m_page.get(), &LivePage::pointedNodeChanged, this, watch);
        QSignalSpy reveal(m_page.get(), &LivePage::revealWanted);
        QSignalSpy reset(m_page->stylesModel(), &QAbstractItemModel::modelReset);
        settle();
        report({.element = picture, .pointedAt = before});
        settle();
        // The page has noticed the choice, or it is told now.
        QVERIFY(calls(u"wakaba.watch"_s).contains(heading));
        confirm(heading);
        settle();
        // Even now one can be on its way.
        report({.element = paragraph, .pointedAt = before});
        settle();
        confirm(heading);
        settle();
        QCOMPARE(others, QList<int>());
        QCOMPARE(m_page->pointedNode(), heading);
        QCOMPARE(reveal.count(), 0);
        // The rows stay the same ones, so that a drag goes on.
        QCOMPARE(reset.count(), 0);
        QCOMPARE(m_page->stylesModel()->rowCount(), styleRows);

        // Where the mouse goes afterwards counts again.
        report({.element = paragraph});
        settle();
        QCOMPARE(m_page->pointedNode(), paragraph);
    }

    // The user works with the element that is pointed at anyway: nothing has to be said.
    void choosingWhatIsPointedAtIsFree()
    {
        report({.element = m_html->find(u"h1"_s)});
        settle();
        const auto sent = m_browser->sent.size();
        auto *styles = qobject_cast<StyleModel *>(m_page->stylesModel());
        for (int step = 0; step < 100; ++step)
            styles->choose();
        QCOMPARE(m_browser->sent.size(), sent);
    }

    // Another element was found, but its styles aren't shown yet. What the user presses is
    // about those that are.
    void stylesThatAreSeenAreMeant()
    {
        const int heading = m_html->find(u"h1"_s);
        report({.element = heading});
        settle();
        auto *styles = qobject_cast<StyleModel *>(m_page->stylesModel());
        QSignalSpy reset(styles, &QAbstractItemModel::modelReset);
        report({.element = m_html->find(u"p"_s)});
        while (m_page->pointedNode() == heading)
            QVERIFY(m_browser->answerNext());
        QTest::qSleep(2);
        styles->choose();
        QCOMPARE(m_page->pointedNode(), heading);
        settle();
        confirm(heading);
        settle();
        QCOMPARE(m_page->pointedNode(), heading);
        QCOMPARE(reset.count(), 0);
    }

    // The mouse was quicker than the choice: the page tells that it stays with the mouse.
    void newerMouseWins()
    {
        const int heading = m_html->find(u"h1"_s);
        report({.element = heading});
        settle();
        m_page->pointFromSource(m_html->find(u"p"_s));
        settle();
        report({.element = heading, .pointedAt = pageTime() + 2});
        settle();
        QCOMPARE(m_page->pointedNode(), heading);
    }

    void sourceFollowsTheScrolledPage()
    {
        m_middle = m_html->find(u"p"_s);
        QSignalSpy follow(m_page.get(), &LivePage::followWanted);
        report({.scroll = {0, 100}});
        settle();
        QCOMPARE(follow.count(), 1);
        QCOMPARE(follow.first(), QVariantList({m_middle, 0.25}));

        // Not while the user is busy with the source.
        m_page->touchSource();
        report({.scroll = {0, 200}});
        settle();
        QCOMPARE(follow.count(), 1);
        m_page->touchPage();
        report({.scroll = {0, 300}});
        settle();
        QCOMPARE(follow.count(), 2);
    }

    void fastScrollingAsksOnceAtATime()
    {
        m_middle = m_html->find(u"p"_s);
        const auto questions = [this] {
            return m_browser->sentParams(u"Runtime.evaluate"_s).size();
        };
        const auto before = questions();
        for (int y = 1; y <= 10; ++y)
            report({.scroll = {0, y * 10.0}});
        QCOMPARE(questions(), before + 1);
        settle();
        QCOMPARE(questions(), before + 2);
    }

    void openedPicturesAreEntered()
    {
        const int picture = m_html->find(u"svg"_s);
        auto *source = qobject_cast<SourceModel *>(m_page->sourceModel());
        const int fold = foldIdOf(picture, FoldKind::Contents);
        source->toggleFold(fold);
        settle();
        QCOMPARE(calls(u"wakaba.setEntered"_s), QList({picture}));
        source->toggleFold(fold);
        settle();
        QCOMPARE(calls(u"wakaba.setEntered"_s), QList({picture, picture}));
    }

    void darkPage()
    {
        QVERIFY(!m_page->isDark());
        QSignalSpy changed(m_page.get(), &LivePage::darkChanged);
        report({.background = u"rgb(17, 38, 72)"_s});
        QVERIFY(m_page->isDark());
        QCOMPARE(changed.count(), 1);
    }

    void leavingThePage()
    {
        report({.element = m_html->find(u"h1"_s)});
        settle();
        m_browser->event(u"Runtime.executionContextsCleared"_s);
        QCOMPARE(m_page->pointedNode(), 0);
        QCOMPARE(m_page->pointedBox(), QRectF());
        QCOMPARE(rows(), 0);
        QCOMPARE(m_page->stylesModel()->rowCount(), 0);

        m_browser->event(u"DOM.documentUpdated"_s);
        settle();
        QCOMPARE(rows(), 6);
    }
};

QTEST_GUILESS_MAIN(TestLivePage)
#include "tst_livepage.moc"
