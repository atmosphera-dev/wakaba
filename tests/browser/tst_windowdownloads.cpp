// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// Downloads in the window of the program, and what is asked before it closes.

#include "downloadlist.h"
#include "fileserver.h"
#include "platform.h"
#include "windowfortests.h"

#include <QPointer>
#include <QTemporaryDir>
#include <QWindow>

#include <memory>

using namespace wakaba;
using namespace Qt::StringLiterals;
using Kind = PageDialogs::Kind;

namespace {

const QColor green(0, 0xa0, 0);

class DownloadWindow : public Window
{
public:
    DownloadWindow(Engine &engine, const QUrl &address, const QSize &size, const QString &folder)
        : Window(engine, address, size), list(QStringList{folder})
    {
        window->setProperty("downloads", QVariant::fromValue(&list));
    }
    // The list goes last, as in the program.
    ~DownloadWindow() { delete window; }

    // Clicks on what starts the download, once it can be seen.
    bool start() const
    {
        const QPoint button = place(50, 50);
        if (!QTest::qWaitFor([&] { return pixel(*this, button.x(), button.y()) == green; },
                             patience))
            return false;
        QTest::mouseMove(window, button);
        QTest::mouseClick(window, Qt::LeftButton, {}, button);
        return true;
    }
    QVariant value(DownloadList::Role role, int row = 0) const
    {
        return list.data(list.index(row), role);
    }
    int phase(int row = 0) const
    {
        return row < list.rowCount() ? value(DownloadList::PhaseRole, row).toInt() : -1;
    }
    bool isAsked() const
    {
        return QTest::qWaitFor([&] { return phase() == DownloadList::Asking; }, patience);
    }
    // A download that is halfway and goes no further by itself.
    bool saveHalf() const
    {
        if (!start() || !isAsked() || !button(u"Save"_s))
            return false;
        window->grabWindow();
        click(button(u"Save"_s));
        return QTest::qWaitFor([&] { return value(DownloadList::ProgressRole).toDouble() == 0.5; },
                               patience);
    }
    QQuickItem *closingQuestion() const { return itemWith("text", u"Close this window?"_s); }
    // Asked again, because the page may still be arriving.
    bool pageSays(const QString &title) const
    {
        const auto says = [&] {
            run(view, u"document.title = '%1'"_s.arg(title));
            return QTest::qWaitFor([&] { return view->title() == title; }, 300);
        };
        return QTest::qWaitFor(says, patience);
    }

    DownloadList list;
};

} // namespace

class TestWindowDownloads : public QObject
{
    Q_OBJECT

public:
    explicit TestWindowDownloads(Engine &engine) : m_engine(engine) { }

private:
    Engine &m_engine;
    FileServer m_server;
    std::unique_ptr<QTemporaryDir> m_folder;

    std::unique_ptr<DownloadWindow> open(const QString &kind, const QString &target = u"/file"_s,
                                         const QSize &size = {1200, 700})
    {
        const QUrl address = m_server.address(u"/page?kind=%1&target=%2"_s.arg(kind, target));
        auto window = std::make_unique<DownloadWindow>(m_engine, address, size, m_folder->path());
        return QTest::qWaitForWindowActive(window->window) ? std::move(window) : nullptr;
    }
    QStringList files() const
    {
        return QDir(m_folder->path())
                .entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDir::Name);
    }

private slots:
    void init()
    {
        m_folder = std::make_unique<QTemporaryDir>();
        QVERIFY(m_folder->isValid());
    }
    // Alloy keeps one empty process ready for the next page.
    void cleanup()
    {
        m_server.loseConnection();
        QTRY_VERIFY_WITH_TIMEOUT(pageProcesses().size() <= 1, patience);
    }

    void saving()
    {
        const auto window = open(u"link"_s);
        QVERIFY(window);
        const double top = window->view->mapToScene({}).y();
        QVERIFY(window->start());
        QVERIFY(window->isAsked());
        // The page makes room for the strip.
        QTRY_COMPARE(window->view->mapToScene({}).y(), top + 57);
        QVERIFY(files().isEmpty());

        QQuickItem *name = window->itemWith("text", u"volcano.bin"_s);
        QVERIFY(name);
        window->click(name);
        QTest::keySequence(window->window, QKeySequence::SelectAll);
        for (const char letter : "lava.bin"_ba)
            QTest::keyClick(window->window, letter);
        window->click(window->button(u"Save"_s));
        QTRY_COMPARE_WITH_TIMEOUT(window->phase(), DownloadList::Saved, patience);
        QCOMPARE(files(), {u"lava.bin"_s});
        QCOMPARE(readFile(m_folder->filePath(u"lava.bin"_s)), fileContent());
        QTRY_VERIFY(window->itemWith("text", u"Saved to"_s));

        window->click(window->itemWith("label", u"Dismiss"_s));
        QTRY_COMPARE(window->list.rowCount(), 0);
        QTRY_COMPARE(window->view->mapToScene({}).y(), top);
        QCOMPARE(files(), {u"lava.bin"_s});
    }

    // Much of the file can be there before the kid says where it belongs.
    void arrivingWhileAsked()
    {
        const auto inside = [] {
            return QDir(QDir::tempPath())
                    .entryList(QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot);
        };
        const QStringList before = inside();
        const auto window = open(u"link"_s, u"/large"_s);
        QVERIFY(window);
        QVERIFY(window->start());
        QVERIFY(window->isAsked());
        QVERIFY(QFileInfo(QDir::tempPath()).fileName().startsWith(u"wakaba-"));
        QTRY_VERIFY(inside().size() > before.size());
        window->window->grabWindow();
        window->click(window->button(u"Cancel"_s));
        QTRY_COMPARE_WITH_TIMEOUT(inside(), before, patience);
        QVERIFY(files().isEmpty());
    }

    void anotherFolder()
    {
        const ScopedQuickDialogs quickDialogs;
        QTemporaryDir other;
        const auto window = open(u"link"_s);
        QVERIFY(window);
        QVERIFY(window->start());
        QVERIFY(window->isAsked());
        const auto dialog = [&] { return window->window->findChild<QObject *>(u"folderDialog"_s); };
        const auto choose = [&] {
            QQuickItem *folders =
                    window->itemWith("folder", window->value(DownloadList::FolderRole));
            QMetaObject::invokeMethod(folders, "otherFolderRequested");
        };
        QVERIFY(!dialog());
        choose();
        QTRY_VERIFY(dialog());
        const QPointer<QObject> retiredDialog = dialog();
        QuickDialogSurface surface;
        QTRY_VERIFY((surface = QuickDialogSurface::find(window->window, "QQuickFolderDialogImpl")).shown());
        QQuickItem *strips = window->itemWith("mostShown", 200);
        QVERIFY(strips);
        QVERIFY(QMetaObject::invokeMethod(strips, "closeChooser"));
        QTRY_VERIFY(!dialog());
        QTRY_VERIFY(retiredDialog.isNull());
        QTRY_VERIFY(surface.retired());
        QCOMPARE(window->phase(), DownloadList::Asking);
        QCOMPARE(window->value(DownloadList::FolderRole).toInt(), 0);

        choose();
        QTRY_VERIFY(dialog());
        QVERIFY(retiredDialog.isNull());
        QTRY_VERIFY((surface = QuickDialogSurface::find(window->window, "QQuickFolderDialogImpl")).shown());
        QVERIFY(QMetaObject::invokeMethod(dialog(), "reject"));
        QTRY_VERIFY(!dialog());
        QTRY_VERIFY(surface.retired());
        QCOMPARE(window->value(DownloadList::FolderRole).toInt(), 0);

        // Another name was typed before; it stays.
        QQuickItem *name = window->itemWith("text", u"volcano.bin"_s);
        name->setProperty("text", u"lava.bin"_s);
        choose();
        QTRY_VERIFY(dialog());
        QTRY_VERIFY((surface = QuickDialogSurface::find(window->window, "QQuickFolderDialogImpl")).shown());
        dialog()->setProperty("selectedFolder", QUrl::fromLocalFile(other.path()));
        QVERIFY(QMetaObject::invokeMethod(dialog(), "accept"));
        QTRY_VERIFY(!dialog());
        QTRY_VERIFY(surface.retired());
        QCOMPARE(window->value(DownloadList::FolderRole).toInt(), 1);
        const QStringList shown = window->value(DownloadList::FoldersRole).toStringList();
        QTRY_VERIFY(window->itemWith("text", shown.at(1)));

        window->click(window->button(u"Save"_s));
        QTRY_COMPARE_WITH_TIMEOUT(window->phase(), DownloadList::Saved, patience);
        QVERIFY(files().isEmpty());
        QCOMPARE(readFile(other.filePath(u"lava.bin"_s)), fileContent());
    }

    // The page keeps its place, and the question is always in view.
    void many()
    {
        const bool withoutScreen =
                platform::displayBackend(QProcessEnvironment::systemEnvironment()) == "headless";
        const auto window = open(u"three"_s, {}, {900, 560});
        QVERIFY(window);
        QQuickItem *strips = nullptr;
        QTRY_VERIFY(strips = window->itemWith("mostShown", 200));
        const auto viewport = [&] { return strips->mapRectToScene(strips->boundingRect()); };
        for (int round = 0; round < 3; ++round) {
            QVERIFY(window->start());
            for (int row = 3 * round; row < 3 * round + 3; ++row) {
                // Says so itself when that has changed in Alloy.
                if (withoutScreen && row == 1) {
                    QEXPECT_FAIL("",
                                 "Without an X server the engine has no screen, and Chromium then "
                                 "denies all downloads after the first without asking",
                                 Abort);
                }
                QTRY_COMPARE_WITH_TIMEOUT(window->phase(row), DownloadList::Asking, patience);
                QQuickItem *save = nullptr;
                QTRY_VERIFY(save = window->button(u"Save"_s));
                const auto isInView = [&] {
                    return viewport().contains(save->mapRectToScene(save->boundingRect()));
                };
                QTRY_VERIFY2(isInView(), qPrintable(QString::number(save->mapToScene({}).y())));
                // Until everything is where it was drawn.
                window->window->grabWindow();
                window->click(save);
                QTRY_COMPARE_WITH_TIMEOUT(window->phase(row), DownloadList::Saved, patience);
            }
        }
        QCOMPARE(files().size(), 9);
        QTRY_COMPARE(strips->height(), 200);
        QVERIFY(window->view->mapToScene({}).y() >= viewport().bottom());
        // What is scrolled away doesn't show on the address row.
        const double scale = window->window->effectiveDevicePixelRatio();
        const QImage picture = window->window->grabWindow();
        const auto colorAt = [&](int y) {
            return picture.pixelColor(int(300 * scale), int(y * scale));
        };
        QCOMPARE(colorAt(103), colorAt(52));
        QVERIFY(window->view->height() > 0);
        QCOMPARE(window->view->mapToScene({0, window->view->height()}).y(),
                 qreal(window->window->height()));
    }

    // With two strips a small window scrolls as a whole. Dragging in the page still belongs
    // to the page.
    void draggingInASmallWindow()
    {
        const auto window = open(u"link"_s, u"/file"_s, {480, 320});
        QVERIFY(window);
        QVERIFY(window->start());
        QVERIFY(window->isAsked());
        window->window->grabWindow();
        window->click(window->button(u"Save"_s));
        QTRY_COMPARE_WITH_TIMEOUT(window->phase(), DownloadList::Saved, patience);
        window->window->grabWindow();
        QVERIFY(window->start());
        QTRY_COMPARE_WITH_TIMEOUT(window->phase(1), DownloadList::Asking, patience);
        const auto isScrolling = [&](QQuickItem *item) {
            return item->property("vertical").toBool() && item->isAncestorOf(window->view)
                    && item->property("contentLength").toReal() > item->height();
        };
        QQuickItem *area = nullptr;
        QTRY_VERIFY(area = findItem(window->window->contentItem(), isScrolling));
        window->window->grabWindow();
        run(window->view,
            u"addEventListener('mousemove', event => {"
            " if (event.buttons) document.title = 'dragged to ' + event.clientY; });"
            " document.title = 'ready'"_s);
        QTRY_COMPARE_WITH_TIMEOUT(window->view->title(), u"ready"_s, patience);

        const double offset = area->property("offset").toDouble();
        const QPoint start = window->place(250, 48);
        QTest::mousePress(window->window, Qt::LeftButton, {}, start);
        for (int distance = 4; distance <= 40; distance += 4)
            QTest::mouseMove(window->window, start - QPoint(0, distance));
        QTRY_COMPARE_WITH_TIMEOUT(window->view->title(), u"dragged to 8"_s, patience);
        QTest::mouseRelease(window->window, Qt::LeftButton, {}, start - QPoint(0, 40));
        QCOMPARE(area->property("offset").toDouble(), offset);
    }

    void pageThatKeepsAsking()
    {
        const auto window = open(u"link"_s);
        QVERIFY(window);
        const auto stop = [&] { return window->button(u"Stop asking for this page"_s); };
        for (int refused = 0; refused < 2; ++refused) {
            QVERIFY(window->start());
            QVERIFY(window->isAsked());
            window->window->grabWindow();
            QVERIFY(!stop());
            window->click(window->button(u"Cancel"_s));
            QTRY_COMPARE(window->list.rowCount(), 0);
            window->window->grabWindow();
        }
        QVERIFY(window->start());
        QTRY_VERIFY(stop());
        window->window->grabWindow();
        window->click(stop());
        QTRY_COMPARE(window->list.rowCount(), 0);
        window->window->grabWindow();
        // The page can offer what it likes now.
        QVERIFY(window->start());
        QTest::qWait(1000);
        QCOMPARE(window->list.rowCount(), 0);

        // Whoever comes back wants to be asked.
        QVERIFY(window->pageSays(u"before"_s));
        window->view->reload();
        QTRY_VERIFY_WITH_TIMEOUT(window->view->title() != u"before", patience);
        QTRY_VERIFY_WITH_TIMEOUT(!window->view->isLoading(), patience);
        runWhenDrawn(window->view, u"document.title = 'drawn'"_s);
        QTRY_COMPARE_WITH_TIMEOUT(window->view->title(), u"drawn"_s, patience);
        QVERIFY(window->start());
        QVERIFY(window->isAsked());
        QVERIFY(!stop());
    }

    void closingWhileSaving()
    {
        auto window = open(u"link"_s, u"/slow"_s);
        QVERIFY(window);
        QVERIFY(window->saveHalf());
        window->window->close();
        QTRY_VERIFY(window->closingQuestion());
        QVERIFY(window->window->isVisible());
        // Again changes nothing.
        window->window->close();
        QVERIFY(window->press(u"Stay here"_s));
        QTRY_VERIFY(!window->closingQuestion());
        QVERIFY(window->window->isVisible());
        QCOMPARE(window->phase(), DownloadList::Saving);
        QVERIFY(window->pageSays(u"still here"_s));

        window->window->close();
        QTRY_VERIFY(window->closingQuestion());
        QVERIFY(window->press(u"Close"_s));
        QTRY_VERIFY_WITH_TIMEOUT(!window->window->isVisible(), patience);
        window.reset();
        QTRY_COMPARE(files(), QStringList());
    }

    // One question at a time, and the page stays until all are answered.
    void pageAsksFirst()
    {
        auto window = open(u"link"_s, u"/slow"_s);
        QVERIFY(window);
        QVERIFY(window->pageSays(u"loaded"_s));
        // Whether it is told that it ends.
        run(window->view,
            u"onbeforeunload = event => event.preventDefault();"
            " onpagehide = () => document.title = 'told'"_s);
        QVERIFY(window->saveHalf());
        for (const bool stays : {true, false}) {
            window->window->close();
            QTRY_COMPARE(window->view->dialogs()->kind(), Kind::Close);
            QVERIFY(!window->closingQuestion());
            QVERIFY(window->press(u"Close"_s));
            QTRY_VERIFY(window->closingQuestion());
            QCOMPARE(window->view->dialogs()->kind(), Kind::None);
            if (!stays)
                break;
            QVERIFY(window->press(u"Stay here"_s));
            QTRY_VERIFY(!window->closingQuestion());
            QCOMPARE(window->view->title(), stays ? u"loaded"_s : QString());
            QVERIFY(!window->view->isLoading());
            // It can ask things again.
            run(window->view, u"alert('Boo')"_s);
            QTRY_COMPARE(window->view->dialogs()->kind(), Kind::Alert);
            QVERIFY(window->press(u"OK"_s));
        }
        QVERIFY(window->press(u"Close"_s));
        QTRY_VERIFY_WITH_TIMEOUT(!window->window->isVisible(), patience);
        window.reset();
        QTRY_COMPARE(files(), QStringList());
    }

    void savedWhileAsked()
    {
        const auto window = open(u"link"_s, u"/slow"_s);
        QVERIFY(window);
        QVERIFY(window->saveHalf());
        window->window->close();
        QTRY_VERIFY(window->closingQuestion());
        m_server.sendRest();
        QTRY_VERIFY_WITH_TIMEOUT(!window->window->isVisible(), patience);
        QCOMPARE(readFile(m_folder->filePath(u"volcano.bin"_s)), fileContent());
    }

    // It never answers, so it isn't waited for.
    void busyPage()
    {
        const auto window = open(u"link"_s, u"/slow"_s);
        QVERIFY(window);
        QVERIFY(window->saveHalf());
        run(window->view, u"setTimeout(() => { for (;;); })"_s);
        QTest::qWait(300);
        window->window->close();
        QTRY_VERIFY_WITH_TIMEOUT(window->closingQuestion(), patience);
        QVERIFY(window->press(u"Close"_s));
        QTRY_VERIFY_WITH_TIMEOUT(!window->window->isVisible(), patience);
    }

    // The page is gone for the user, so it has nothing to ask any more.
    void closedPageAsksNothing()
    {
        const auto window = open(u"link"_s, u"/slow"_s);
        QVERIFY(window);
        QVERIFY(window->pageSays(u"loaded"_s));
        run(window->view, u"onbeforeunload = event => event.preventDefault()"_s);
        QVERIFY(window->saveHalf());
        QSignalSpy asked(window->view->dialogs(), &PageDialogs::changed);
        QSignalSpy closed(window->view, &PageView::closed);
        run(window->view,
            u"onbeforeunload = null; close();"
            " onbeforeunload = event => event.preventDefault()"_s);
        QTRY_COMPARE_WITH_TIMEOUT(closed.size(), 1, patience);
        const int before = m_server.ticks;
        QTRY_VERIFY_WITH_TIMEOUT(pageProcesses().size() >= 1, patience);
        QTest::qWait(1000);
        QCOMPARE(asked.size(), 0);
        QCOMPARE(window->phase(), DownloadList::Saving);
        QVERIFY2(m_server.ticks < before + 15,
                 qPrintable(QString::number(m_server.ticks - before)));
        m_server.sendRest();
        QTRY_COMPARE_WITH_TIMEOUT(window->phase(), DownloadList::Saved, patience);
        QCOMPARE(readFile(m_folder->filePath(u"volcano.bin"_s)), fileContent());
    }
};

WAKABA_BROWSER_TEST_MAIN(TestWindowDownloads)
#include "tst_windowdownloads.moc"
