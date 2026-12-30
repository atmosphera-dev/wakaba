// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// What pages ask, offer and save belongs to their tab, and what is asked before a tab or the
// window closes, in the real window with real pages.

#include "downloadlist.h"
#include "fileserver.h"
#include "untrustedserver.h"
#include "windowfortests.h"
#include "windowtabs.h"

#include <QPointer>
#include <QTemporaryDir>
#include <QWindow>

#include <memory>

using namespace wakaba;
using namespace Qt::StringLiterals;
using Kind = PageDialogs::Kind;

namespace {

const QColor green(0, 0xa0, 0);

class TabWindow : public Window
{
public:
    TabWindow(Engine &engine, const QUrl &address, const QString &folder)
        : Window(engine, address), list(QStringList{folder})
    {
        if (!useDownloads(window, &list))
            qFatal("The window has no downloads");
        tabs = window->property("tabs").value<WindowTabs *>();
        if (!tabs)
            qFatal("The window has no tabs");
    }
    // The list goes last, as in the program.
    ~TabWindow() { program.reset(); }

    PageView *page() const { return window->property("view").value<PageView *>(); }
    TabId tab(int row) const { return tabs->index(row).data(TabListModel::IdRole).toLongLong(); }
    int activeRow() const { return tabs->rowOf(tabs->activeTab()); }
    bool isMarked(int row) const
    {
        return tabs->index(row).data(TabListModel::AskingRole).toBool();
    }
    void showTab(int row)
    {
        tabs->choose(tab(row));
        view = page();
    }
    bool isLoaded(const PageView *page) const
    {
        return QTest::qWaitFor(
                [&] { return !page->isEmpty() && !page->isLoading() && !page->title().isEmpty(); },
                patience);
    }
    // Another tab with this page, which is the active one then.
    PageView *open(const QUrl &address)
    {
        tabs->add();
        view = page();
        view->open(address);
        return isLoaded(view) ? view : nullptr;
    }

    QQuickItem *card() const { return itemWith("ready", true); }
    QQuickItem *closingQuestion() const { return itemWith("text", u"Close now?"_s); }
    int phase() const
    {
        return list.rowCount() == 0 ? -1
                                    : list.data(list.index(0), DownloadList::PhaseRole).toInt();
    }
    // A download from the active tab that is halfway and goes no further by itself.
    bool saveHalf() const
    {
        const QPoint start = place(50, 50);
        if (!QTest::qWaitFor([&] { return pixel(*this, start.x(), start.y()) == green; }, patience))
            return false;
        QTest::mouseMove(window, start);
        QTest::mouseClick(window, Qt::LeftButton, {}, start);
        if (!QTest::qWaitFor([&] { return phase() == DownloadList::Asking && button(u"Save"_s); },
                             patience))
            return false;
        window->grabWindow();
        click(button(u"Save"_s));
        return QTest::qWaitFor(
                [&] {
                    return list.data(list.index(0), DownloadList::ProgressRole).toDouble() == 0.5;
                },
                patience);
    }

    DownloadList list;
    WindowTabs *tabs = nullptr;
};

const QString asksBeforeItEnds = u"onbeforeunload = event => event.preventDefault()"_s;

} // namespace

class TestTabQuestions : public QObject
{
    Q_OBJECT

public:
    explicit TestTabQuestions(Engine &engine) : m_engine(engine) { }

private:
    Engine &m_engine;
    PageServer m_server;
    FileServer m_files;
    std::unique_ptr<QTemporaryDir> m_folder;

    std::unique_ptr<TabWindow> open(const QUrl &address)
    {
        auto window = std::make_unique<TabWindow>(m_engine, address, m_folder->path());
        return QTest::qWaitForWindowActive(window->window) && window->isLoaded(window->view)
                ? std::move(window)
                : nullptr;
    }
    // Pages of different sites, so that one that waits doesn't hold up the others.
    QUrl page(const QString &name, const QString &host = u"127.0.0.1"_s) const
    {
        QUrl result = m_server.address(name);
        result.setHost(host);
        return result;
    }
    QUrl offer() const { return m_files.address(u"/page?kind=link&target=/slow"_s); }

private slots:
    void init()
    {
        m_folder = std::make_unique<QTemporaryDir>();
        QVERIFY(m_folder->isValid());
        m_server.clear();
    }
    void cleanup()
    {
        m_files.loseConnection();
        // The engine keeps one process ready for the next page.
        QTRY_VERIFY_WITH_TIMEOUT(pageProcesses().size() <= 1, patience);
    }

    void questionInAHiddenTab()
    {
        const auto window = open(page(u"dialogs.html"_s));
        QVERIFY(window);
        PageView *asking = window->view;
        PageView *other = window->open(page(u"strict.html"_s, u"localhost"_s));
        QVERIFY(other);
        run(asking, u"say('answer ' + confirm('Shall I?'))"_s);
        QTRY_COMPARE(asking->dialogs()->kind(), Kind::Confirm);
        QTRY_VERIFY(window->isMarked(0));
        QVERIFY(!window->isMarked(1));
        QTRY_VERIFY(window->itemWith("glyph", u"question"_s));
        // It stays where it is.
        QTest::qWait(600);
        QCOMPARE(window->activeRow(), 1);
        QVERIFY(!window->card());
        QCOMPARE(other->dialogs()->kind(), Kind::None);
        QTest::keyClick(window->window, Qt::Key_Return);
        QCOMPARE(asking->dialogs()->kind(), Kind::Confirm);

        // A key for the last page must not answer what nobody has read yet.
        window->showTab(0);
        QTest::keyClick(window->window, Qt::Key_Return);
        QCOMPARE(asking->dialogs()->kind(), Kind::Confirm);
        QTRY_VERIFY(window->card());
        QVERIFY(!window->itemWith("glyph", u"question"_s));
        // And it waits again when the kid looks at something else.
        window->showTab(1);
        QTRY_VERIFY(!window->card());
        QVERIFY(window->isMarked(0));
        window->showTab(0);
        QVERIFY(window->press(u"OK"_s));
        QTRY_VERIFY(m_server.said().contains(u"answer true"_s));
        QVERIFY(!window->isMarked(0));
    }

    void allNoticeStrips_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("1440x900") << QSize(1440, 900);
        QTest::newRow("900x600") << QSize(900, 600);
    }
    void allNoticeStrips()
    {
        QFETCH(QSize, size);
        const auto window = std::make_unique<TabWindow>(m_engine, offer(), m_folder->path());
        window->resize(size);
        QVERIFY(QTest::qWaitForWindowActive(window->window));
        QVERIFY(window->saveHalf());
        QVERIFY(window->open(page(u"dialogs.html"_s, u"localhost"_s)));
        QVERIFY(window->open(page(u"popups.html?loop"_s)));
        QTRY_VERIFY(window->tabs->isPopupBlocked());
        QCOMPARE(window->tabs->rowCount(), 3);
        const auto notices =
                shownOwner(window->window)->findChildren<QQuickItem *>(u"unprotectedNotice"_s);
        QCOMPARE(notices.size(), 1);
        auto *notice = notices.first();
        auto *context = window->window->property("context").value<BrowsingContext *>();
        QTRY_COMPARE(notice->isVisible(), context->isUnprotected());
        QQuickItem *popup = nullptr;
        QQuickItem *download = nullptr;
        QTRY_VERIFY(popup = window->itemWith("text", u"This site tried to open another page"_s));
        QTRY_VERIFY(download = window->itemWith("fileName", u"volcano.bin"_s));
        const auto rectangle = [](QQuickItem *item) {
            return item->mapRectToScene(item->boundingRect());
        };
        QTRY_VERIFY(rectangle(popup).bottom() <= rectangle(download).top());
        if (notice->isVisible()) {
            QVERIFY(rectangle(popup).bottom() <= rectangle(notice).top());
            QVERIFY(rectangle(notice).bottom() <= rectangle(download).top());
        }
        // The notices of the window remain, while the popup notice belongs to its tab.
        window->showTab(1);
        QVERIFY(!window->itemWith("text", u"This site tried to open another page"_s));
        QVERIFY(download->isVisible());
        QCOMPARE(notice->isVisible(), context->isUnprotected());
        window->showTab(2);
        QTRY_VERIFY(window->itemWith("text", u"This site tried to open another page"_s));
    }

    void silenceIsForOneTab()
    {
        const auto window = open(page(u"dialogs.html"_s));
        QVERIFY(window);
        PageView *silent = window->view;
        for (int i = 0; i < 2; ++i) {
            run(silent, u"alert('Boo')"_s);
            QTRY_COMPARE(silent->dialogs()->kind(), Kind::Alert);
            if (i == 0)
                QVERIFY(window->press(u"OK"_s));
        }
        QTRY_VERIFY(silent->dialogs()->canSilence());
        silent->dialogs()->silence();
        PageView *other = window->open(page(u"dialogs.html"_s, u"localhost"_s));
        QVERIFY(other);
        run(other, u"alert('Me too')"_s);
        QTRY_COMPARE(other->dialogs()->kind(), Kind::Alert);
        run(silent, u"alert('Boo'); say('went on')"_s);
        QTRY_VERIFY(m_server.said().contains(u"went on"_s));
        QCOMPARE(silent->dialogs()->kind(), Kind::None);
        QVERIFY(window->press(u"OK"_s));
    }

    // The dialog of the desktop would be over the wrong page.
    void filesForAHiddenTab()
    {
        const ScopedQuickDialogs quickDialogs;
        const auto window = open(page(u"dialogs.html"_s));
        QVERIFY(window);
        PageView *asking = window->view;
        QVERIFY(window->open(page(u"strict.html"_s, u"localhost"_s)));
        const auto dialog = [&] { return window->object(u"fileDialog"_s); };
        QSignalSpy changed(asking->files(), &FileRequest::changed);
        window->showTab(0);
        run(asking, u"document.getElementById('file').click()"_s);
        QTRY_COMPARE(asking->files()->kind(), FileRequest::Kind::File);
        QTRY_VERIFY(dialog());
        const QPointer<QObject> firstDialog = dialog();
        QuickDialogSurface surface;
        QTRY_VERIFY((surface = QuickDialogSurface::find(window->window, "QQuickFileDialogImpl"))
                            .shown());
        QCOMPARE(changed.size(), 1);
        window->showTab(1);
        QTRY_VERIFY(!dialog());
        QTRY_VERIFY(firstDialog.isNull());
        QTRY_VERIFY(surface.retired());
        QVERIFY(window->isMarked(0));
        QCOMPARE(asking->files()->kind(), FileRequest::Kind::File);
        QCOMPARE(changed.size(), 1);
        QVERIFY(!m_server.said().contains(u"no files"_s));
        window->showTab(0);
        QTRY_VERIFY(dialog());
        QVERIFY(firstDialog.isNull());
        QTRY_VERIFY((surface = QuickDialogSurface::find(window->window, "QQuickFileDialogImpl"))
                            .shown());
        QCOMPARE(changed.size(), 1);
        QVERIFY(QMetaObject::invokeMethod(dialog(), "reject"));
        QTRY_VERIFY(m_server.said().contains(u"no files"_s));
        QTRY_COMPARE(asking->files()->kind(), FileRequest::Kind::None);
        QTRY_VERIFY(!dialog());
        QTRY_VERIFY(surface.retired());
        QCOMPARE(changed.size(), 2);
        QCOMPARE(m_server.said().count(u"no files"_s), 1);
        QVERIFY(!window->isMarked(0));
    }

    // The menu is about one page, and so is its way to the source.
    void menuEndsWithItsTab()
    {
        const auto window = open(page(u"dialogs.html"_s));
        QVERIFY(window);
        PageView *first = window->view;
        QVERIFY(window->open(page(u"dialogs.html"_s, u"localhost"_s)));
        window->showTab(0);
        QTRY_VERIFY(window->source() && window->source()->rowCount() > 5);
        QVERIFY(window->openMenu(100, 40));
        window->showTab(1);
        QTRY_VERIFY(!first->target()->isActive());
        QTRY_VERIFY(!window->menuEntry(u"Reload"_s));

        QTRY_VERIFY(window->source() && window->source()->rowCount() > 5);
        QVERIFY(window->openMenu(50, 145));
        QVERIFY(window->choose(u"Show in source"_s));
        QTRY_VERIFY2(window->pointedText().startsWith(u"<img"), qPrintable(window->pointedText()));
        window->showTab(0);
        QVERIFY(!window->pointedText().startsWith(u"<img"));
    }

    // Closed while another tab is shown: the kid has to see what is asked.
    void closingAHiddenTab()
    {
        const auto window = open(page(u"dialogs.html"_s));
        QVERIFY(window);
        PageView *asking = window->view;
        run(asking, asksBeforeItEnds);
        QVERIFY(window->open(page(u"strict.html"_s, u"localhost"_s)));
        for (const bool stays : {true, false}) {
            window->showTab(1);
            window->tabs->requestClose(window->tab(0));
            QTRY_COMPARE(asking->dialogs()->kind(), Kind::Close);
            QCOMPARE(window->activeRow(), 0);
            QTRY_VERIFY(window->card());
            // Longer than a page may take to close.
            QTest::qWait(3500);
            QCOMPARE(window->tabs->rowCount(), 2);
            QCOMPARE(asking->dialogs()->kind(), Kind::Close);
            QVERIFY(window->press(stays ? u"Stay here"_s : u"Close"_s));
            QTRY_COMPARE(window->tabs->rowCount(), stays ? 2 : 1);
        }
        QVERIFY(!window->isClosed());
    }

    void closingTheWindow()
    {
        const auto window = open(page(u"dialogs.html"_s));
        QVERIFY(window);
        PageView *first = window->view;
        // While it is shown: the engine only lets pages ask that were used.
        const QString asks = asksBeforeItEnds + u"; onpagehide = () => document.title = 'told'"_s;
        run(first, asks);
        QVERIFY(window->open(page(u"strict.html"_s, u"localhost"_s)));
        PageView *last = window->open(page(u"dialogs.html"_s, u"localhost"_s));
        QVERIFY(last);
        run(last, asks);
        window->showTab(1);

        // The shown one has nothing to say. Then one after the other.
        window->window->close();
        QTRY_COMPARE(first->dialogs()->kind(), Kind::Close);
        QCOMPARE(window->activeRow(), 0);
        QTest::qWait(300);
        QCOMPARE(last->dialogs()->kind(), Kind::None);
        // Whoever looks elsewhere meanwhile is led back.
        window->showTab(1);
        QVERIFY(window->isMarked(0));
        window->window->close();
        QCOMPARE(window->activeRow(), 0);
        QVERIFY(window->press(u"Close"_s));
        QTRY_COMPARE(last->dialogs()->kind(), Kind::Close);
        QCOMPARE(window->activeRow(), 2);
        QCOMPARE(first->dialogs()->kind(), Kind::None);
        QVERIFY(window->press(u"Stay here"_s));
        QTRY_COMPARE(last->dialogs()->kind(), Kind::None);
        QTest::qWait(500);
        QVERIFY(!window->isClosed());
        QCOMPARE(window->tabs->rowCount(), 3);
        // Nobody was told that it ends, and all can ask again.
        QCOMPARE(first->title(), u"Dialogs"_s);
        QCOMPARE(last->title(), u"Dialogs"_s);
        window->showTab(0);
        run(first, u"alert('Still here')"_s);
        QTRY_COMPARE(first->dialogs()->kind(), Kind::Alert);
        QVERIFY(window->press(u"OK"_s));

        window->window->close();
        QTRY_COMPARE(first->dialogs()->kind(), Kind::Close);
        QVERIFY(window->press(u"Close"_s));
        QTRY_COMPARE(last->dialogs()->kind(), Kind::Close);
        QVERIFY(window->press(u"Close"_s));
        QTRY_VERIFY_WITH_TIMEOUT(window->isClosed(), patience);
    }

    // Forced removals end the page. An opener's close waits for the kid (user decision).
    void askedPageEnds_data()
    {
        QTest::addColumn<QString>("how");
        QTest::addColumn<bool>("wholeWindow");
        QTest::addColumn<bool>("stay");
        for (const char *how :
             {"opener closes it", "process ends", "tab is taken away", "window is taken away"}) {
            if (QString::fromLatin1(how) == u"opener closes it") {
                for (const bool wholeWindow : {false, true}) {
                    for (const bool stay : {false, true}) {
                        QTest::addRow("opener waits for the kid, %s, %s",
                                      wholeWindow ? "closing the window" : "closing the tab",
                                      stay ? "Stay here" : "Close")
                                << QString::fromLatin1(how) << wholeWindow << stay;
                    }
                }
            } else {
                QTest::addRow("%s, closing the tab", how)
                        << QString::fromLatin1(how) << false << false;
                QTest::addRow("%s, closing the window", how)
                        << QString::fromLatin1(how) << true << false;
            }
        }
    }
    void askedPageEnds()
    {
        QFETCH(QString, how);
        QFETCH(bool, wholeWindow);
        QFETCH(bool, stay);
        auto window = open(page(u"dialogs.html"_s));
        QVERIFY(window);
        PageView *opener = window->view;
        // Of another site: those of the same one stand still together.
        run(opener,
            u"document.getElementById('link').onclick = event => {"
            " event.preventDefault(); opened = window.open('%1') }"_s.arg(
                    page(u"dialogs.html"_s, u"localhost"_s).toString()));
        QTRY_VERIFY((window->moveOnPage(50, 90), window->pointedText().startsWith(u"<a")));
        QTest::mouseClick(window->window, Qt::LeftButton, {}, window->place(50, 90));
        QTRY_COMPARE_WITH_TIMEOUT(window->tabs->rowCount(), 2, patience);
        window->showTab(1);
        QPointer<PageView> asking = window->view;
        QTRY_VERIFY_WITH_TIMEOUT(asking && asking->title() == u"Dialogs" && !asking->isLoading(),
                                 patience);
        run(asking, asksBeforeItEnds + u"; document.title = 'asks'"_s);
        QTRY_COMPARE(asking->title(), u"asks"_s);
        if (wholeWindow)
            window->window->close();
        else
            window->tabs->requestClose(window->tab(1));
        QTRY_VERIFY(!asking || asking->dialogs()->kind() == Kind::Close);
        QVERIFY(asking);

        if (how == u"opener closes it") {
            run(opener, u"opened.close(); document.title = 'opener asked to close'"_s);
            QTRY_COMPARE(opener->title(), u"opener asked to close"_s);
            // It is still visible and asking after the normal close fallback interval.
            // A script must not answer this question instead of the kid.
            QTest::qWait(3500);
            QVERIFY(asking);
            QCOMPARE(asking->dialogs()->kind(), Kind::Close);
            QCOMPARE(window->tabs->rowCount(), 2);
            QVERIFY(!window->isClosed());
            QCOMPARE(window->activeRow(), 1);
            QVERIFY(window->press(stay ? u"Stay here"_s : u"Close"_s));
            if (stay) {
                QTRY_VERIFY(!asking || asking->dialogs()->kind() == Kind::None);
                if (asking) {
                    run(asking, u"document.title = 'still usable'"_s);
                    QTRY_VERIFY_WITH_TIMEOUT(!asking || asking->title() == u"still usable",
                                             patience);
                }
                if (asking) {
                    qInfo("Stay here: page is alive and usable; closing it again");
                    if (wholeWindow)
                        window->window->close();
                    else
                        window->tabs->requestClose(window->tab(1));
                    QTRY_VERIFY(!asking || asking->dialogs()->kind() == Kind::Close);
                    if (asking)
                        QVERIFY(window->press(u"Close"_s));
                } else {
                    qInfo("Stay here: opener's page closed properly; window visible=%d, tabs=%d",
                          !window->isClosed(), window->tabs->rowCount());
                    // A refusal may have cancelled the window-wide close sequence.
                    if (wholeWindow && !window->isClosed())
                        window->window->close();
                }
            }
        } else if (how == u"process ends") {
            for (const pid_t process : pageProcesses())
                kill(process, SIGKILL);
        } else if (how == u"tab is taken away") {
            emit asking->closed();
        } else {
            window.reset();
            return;
        }
        // Closing goes on without it.
        QTRY_VERIFY_WITH_TIMEOUT(wholeWindow ? window->isClosed() : window->tabs->rowCount() == 1,
                                 patience);
    }

    void removedQuestionsDoNotAnswerForTheKid_data()
    {
        QTest::addColumn<bool>("prompt");
        QTest::addColumn<bool>("wholeWindow");
        QTest::addColumn<bool>("hidden");
        for (const bool hidden : {false, true}) {
            QTest::addRow("confirm, tab removed, hidden=%d", hidden) << false << false << hidden;
            QTest::addRow("prompt, tab removed, hidden=%d", hidden) << true << false << hidden;
            QTest::addRow("confirm, window removed, hidden=%d", hidden) << false << true << hidden;
            QTest::addRow("prompt, window removed, hidden=%d", hidden) << true << true << hidden;
        }
    }

    void removedQuestionsDoNotAnswerForTheKid()
    {
        QFETCH(bool, prompt);
        QFETCH(bool, wholeWindow);
        QFETCH(bool, hidden);
        auto window = open(page(u"strict.html"_s));
        QVERIFY(window);
        QPointer<PageView> asking = window->open(page(u"dialogs.html"_s, u"localhost"_s));
        QVERIFY(asking);
        QVERIFY(window->open(page(u"volcano.html"_s)));
        QCOMPARE(window->tabs->rowCount(), 3);
        window->showTab(hidden ? 2 : 1);
        const QString question =
                prompt ? u"prompt('Your name?', 'suggestion')"_s : u"confirm('Shall I?')"_s;
        run(asking,
            u"if (%1) say('accepted'); else say('cancelled'); say('continued')"_s.arg(question));
        QTRY_COMPARE(asking->dialogs()->kind(), prompt ? Kind::Prompt : Kind::Confirm);
        if (wholeWindow) {
            window.reset();
        } else {
            emit asking->closed();
            QTRY_COMPARE(window->tabs->rowCount(), 2);
        }
        QTRY_VERIFY_WITH_TIMEOUT(!asking, patience);
        // One renderer for each remaining simple page, and the engine's spare.
        const int remainingPages = window ? window->tabs->rowCount() : 0;
        QTRY_VERIFY_WITH_TIMEOUT(pageProcesses().size() <= remainingPages + 1, patience);
        // A live page provides an event-loop barrier after teardown. Neither a positive
        // answer nor the cancelled branch of the removed page may have run.
        if (!window)
            window = open(page(u"dialogs.html"_s));
        QVERIFY(window);
        for (int row = 0; row < window->tabs->rowCount(); ++row) {
            window->showTab(row);
            const QString title = u"alive %1"_s.arg(row);
            run(window->page(), u"document.title = '%1'"_s.arg(title));
            QTRY_COMPARE(window->page()->title(), title);
        }
        QVERIFY(!m_server.said().contains(u"accepted"_s));
        QVERIFY(!m_server.said().contains(u"cancelled"_s));
        QVERIFY(!m_server.said().contains(u"continued"_s));
    }

    void downloadGoesOnWithoutItsTab()
    {
        const auto window = open(page(u"strict.html"_s, u"localhost"_s));
        QVERIFY(window);
        window->tabs->add();
        window->view = window->page();
        window->view->open(offer());
        QVERIFY(window->saveHalf());
        window->tabs->requestClose(window->tab(1));
        QTRY_COMPARE(window->tabs->rowCount(), 1);
        QVERIFY(!window->closingQuestion());
        QTest::qWait(500);
        QCOMPARE(window->phase(), DownloadList::Saving);
        QCOMPARE(window->page()->title(), u"Strict"_s);

        // The window doesn't close before the kid has said so.
        window->window->close();
        QTRY_VERIFY(window->closingQuestion());
        QVERIFY(window->press(u"Stay here"_s));
        QTRY_VERIFY(!window->closingQuestion());
        m_files.sendRest();
        QTRY_COMPARE_WITH_TIMEOUT(window->phase(), DownloadList::Saved, patience);
        QCOMPARE(readFile(m_folder->filePath(u"volcano.bin"_s)), fileContent());
        window->window->close();
        QTRY_VERIFY_WITH_TIMEOUT(window->isClosed(), patience);
    }

    // An empty tab takes the place of the last one, and its download goes on: only closing the
    // window ends that, and asks.
    void lastTabWithADownload_data()
    {
        QTest::addColumn<bool>("byItself");
        QTest::newRow("closed by the kid") << false;
        QTest::newRow("closes itself") << true;
    }
    void lastTabWithADownload()
    {
        QFETCH(bool, byItself);
        const auto window = std::make_unique<TabWindow>(m_engine, offer(), m_folder->path());
        QVERIFY(QTest::qWaitForWindowActive(window->window));
        QVERIFY(window->saveHalf());
        const TabId last = window->tab(0);
        if (byItself) {
            run(window->view, u"close()"_s);
        } else {
            run(window->view, asksBeforeItEnds);
            QTest::qWait(200);
            QTest::keyClick(window->window, Qt::Key_W, Qt::ControlModifier);
            QTRY_COMPARE(window->view->dialogs()->kind(), Kind::Close);
            QVERIFY(window->press(u"Close"_s));
        }
        QTRY_VERIFY_WITH_TIMEOUT(window->tabs->rowOf(last) < 0, patience);
        QCOMPARE(window->tabs->rowCount(), 1);
        QVERIFY(window->page()->isEmpty());
        QTest::qWait(500);
        QVERIFY(!window->closingQuestion());
        QCOMPARE(window->phase(), DownloadList::Saving);
        window->window->close();
        QTRY_VERIFY(window->closingQuestion());
        QVERIFY(window->press(u"Stay here"_s));
        QTRY_VERIFY(!window->closingQuestion());
        QVERIFY(!window->isClosed());
        m_files.sendRest();
        QTRY_COMPARE_WITH_TIMEOUT(window->phase(), DownloadList::Saved, patience);
    }

    // Opened with Ctrl, a link can turn out to be a file while another page is shown.
    void downloadFromANewTab()
    {
        const auto window = open(page(u"dialogs.html"_s));
        QVERIFY(window);
        run(window->view, u"document.getElementById('link').href = '/download'"_s);
        QTRY_VERIFY((window->moveOnPage(50, 90), window->pointedText().contains(u"/download")));
        QTest::mouseClick(window->window, Qt::LeftButton, Qt::ControlModifier,
                          window->place(50, 90));
        QTRY_COMPARE_WITH_TIMEOUT(window->phase(), DownloadList::Asking, patience);
        QCOMPARE(window->activeRow(), 0);
    }

    // Wakaba says so, and never tries without encryption instead.
    void badCertificate()
    {
        const auto server = untrustedServer();
        NotingDoor door(server->serverPort());
        const auto window = open(page(u"strict.html"_s, u"localhost"_s));
        QVERIFY(window);
        PageView *other = window->view;
        QSignalSpy arrived(other, &PageView::arrived);
        const QUrl https(u"https://127.0.0.1:%1/"_s.arg(door.serverPort()));
        QUrl http = https;
        http.setScheme(u"http"_s);
        window->tabs->add();
        PageView *bad = window->page();
        bad->open(https, http);
        QTRY_VERIFY_WITH_TIMEOUT(bad->isOwnPage(), patience);
        QTRY_COMPARE(bad->title(), u"Not safe"_s);
        QCOMPARE(bad->shownAddress(), https.toString());
        QVERIFY(door.secure > 0);
        // Not when it is tried again either.
        const int before = door.secure;
        bad->reload();
        QTRY_VERIFY_WITH_TIMEOUT(door.secure > before && !bad->isLoading() && bad->isOwnPage(),
                                 patience);
        QTest::qWait(500);
        QCOMPARE(door.plain, 0);

        window->showTab(0);
        QCOMPARE(arrived.count(), 0);
        QVERIFY(!other->isOwnPage());
        QCOMPARE(other->title(), u"Strict"_s);
        run(other, u"document.title = 'works'"_s);
        QTRY_COMPARE(other->title(), u"works"_s);
    }
};

WAKABA_BROWSER_TEST_MAIN(TestTabQuestions)
#include "tst_tabquestions.moc"
