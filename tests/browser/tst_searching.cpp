// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// Searching in real pages, with the keys that a kid uses.

#include "pageinuse.h"
#include "programfortests.h"

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestSearching : public QObject
{
    Q_OBJECT

public:
    explicit TestSearching(Engine &engine) : m_engine(engine) { }

private:
    BrowserWindow *openPage(EntryKind kind = EntryKind::NoProfile, const QUuid &profile = {})
    {
        BrowserWindow *window = m_program->windows->open(kind, profile);
        if (!Program::isShown(window) || (!profile.isNull() && !Program::unlock(window))
            || !m_program->open(window, u"search.html"_s, u"Search"_s) || !Program::use(window))
            return nullptr;
        m_program->server.clear();
        return window;
    }
    static PageSearch *searchOf(const BrowserWindow *window)
    {
        return Program::pageOf(window)->search();
    }
    static void press(const BrowserWindow *window, int key, Qt::KeyboardModifiers modifiers = {})
    {
        QTest::keyClick(window->window(), Qt::Key(key), modifiers);
    }
    static QString placeIn(const PageSearch *search)
    {
        return u"%1 of %2"_s.arg(search->current()).arg(search->count());
    }
    static bool isAt(const PageSearch *search, const QString &place)
    {
        const bool isThere =
                waitFor([&] { return search->isFinished() && placeIn(search) == place; });
        if (!isThere)
            qWarning() << "At" << placeIn(search) << "and not" << place;
        return isThere;
    }
    // The engine marks what was found with these.
    static bool hasMarks(const BrowserWindow *window)
    {
        const QImage picture = window->window()->grabWindow();
        for (int y = 0; y < picture.height(); ++y) {
            for (int x = 0; x < picture.width(); ++x) {
                const QColor color = picture.pixelColor(x, y);
                if (color == QColor(255, 150, 50) || color == QColor(255, 255, 0))
                    return true;
            }
        }
        return false;
    }
    static bool isScrolled(const BrowserWindow *window)
    {
        PageView *view = Program::pageOf(window);
        static int number = 0;
        const QString asked = u"scrolled %1 "_s.arg(++number);
        run(view, u"document.title = '%1' + (scrollY > 1000)"_s.arg(asked));
        return waitFor([&] { return view->title().startsWith(asked); })
                && view->title().endsWith(u"true"_s);
    }
    bool pageHeard(const QString &what) const
    {
        const QStringList said = m_program->server.said();
        return std::ranges::any_of(said, [&](const QString &each) { return each.contains(what); });
    }

private slots:
    void init() { m_program = std::make_unique<Program>(m_engine); }
    void cleanup() { m_program.reset(); }

    void goesThroughThePage()
    {
        const BrowserWindow *window = openPage();
        QVERIFY(window);
        PageSearch *search = searchOf(window);
        QVERIFY(!hasMarks(window));
        press(window, Qt::Key_F, Qt::ControlModifier);
        QVERIFY(search->isActive());
        search->setWords(u"lemur"_s);
        // In capitals, in the frame, and where one has to scroll to.
        QVERIFY(isAt(search, u"1 of 4"_s));
        QTRY_VERIFY(hasMarks(window));
        QVERIFY(!isScrolled(window));
        press(window, Qt::Key_F3);
        QVERIFY(isAt(search, u"2 of 4"_s));
        QVERIFY(!isScrolled(window));
        // All of the page comes before its frame, which is at the top again.
        press(window, Qt::Key_F3);
        QVERIFY(isAt(search, u"3 of 4"_s));
        QEXPECT_FAIL("", "Alloy 0.3.9 marks this place, but doesn't go there", Continue);
        QVERIFY(QTest::qWaitFor([&] { return isScrolled(window); }));
        press(window, Qt::Key_F3);
        QVERIFY(isAt(search, u"4 of 4"_s));
        QTRY_VERIFY(!isScrolled(window));
        press(window, Qt::Key_F3);
        QVERIFY(isAt(search, u"1 of 4"_s));
        press(window, Qt::Key_F3, Qt::ShiftModifier);
        QVERIFY(isAt(search, u"4 of 4"_s));

        search->setWords(u"zebra"_s);
        QVERIFY(isAt(search, u"0 of 0"_s));
        search->setWords(u"another"_s);
        QVERIFY(isAt(search, u"1 of 1"_s));
        QTRY_VERIFY(hasMarks(window));
        search->end();
        QTRY_VERIFY(!hasMarks(window));
    }

    void pageThatChanges()
    {
        const BrowserWindow *window = openPage();
        QVERIFY(window);
        PageSearch *search = searchOf(window);
        QVERIFY(search->begin());
        search->setWords(u"lemur"_s);
        QVERIFY(isAt(search, u"1 of 4"_s));
        run(Program::pageOf(window),
            u"more.textContent = 'lemur lemur'; document.title = 'More'"_s);
        QTRY_COMPARE(Program::pageOf(window)->title(), u"More"_s);
        press(window, Qt::Key_F3);
        QVERIFY(isAt(search, u"2 of 6"_s));
        run(Program::pageOf(window), u"more.remove(); document.title = 'Fewer'"_s);
        QTRY_COMPARE(Program::pageOf(window)->title(), u"Fewer"_s);
        press(window, Qt::Key_F3, Qt::ShiftModifier);
        QVERIFY(isAt(search, u"1 of 4"_s));
    }

    void fromWhereTheKeyboardIs_data()
    {
        QTest::addColumn<QString>("place");
        QTest::newRow("page") << u"page"_s;
        QTest::newRow("source") << u"source"_s;
        QTest::newRow("address") << u"address"_s;
    }

    void fromWhereTheKeyboardIs()
    {
        QFETCH(QString, place);
        const BrowserWindow *window = openPage();
        QVERIFY(window);
        const Window shown(window->window());
        if (place == u"page") {
            shown.view->forceActiveFocus();
            run(shown.view, u"field.focus()"_s);
            press(window, Qt::Key_A);
            QTRY_VERIFY(pageHeard(u"keydown a"_s));
        } else if (place == u"address") {
            press(window, Qt::Key_L, Qt::ControlModifier);
        } else {
            QQuickItem *lines = shown.itemWith("objectName", u"sourceLines"_s);
            QVERIFY(lines);
            lines->forceActiveFocus(Qt::TabFocusReason);
        }
        QCOMPARE(shown.view->hasActiveFocus(), place == u"page");
        press(window, Qt::Key_F, Qt::ControlModifier);
        QVERIFY(shown.view->search()->isActive());
        shown.view->search()->setWords(u"lemur"_s);
        // It begins where the caret is in the page.
        const bool isBelow = place == u"page";
        QVERIFY(isAt(shown.view->search(), isBelow ? u"3 of 4"_s : u"1 of 4"_s));
        press(window, Qt::Key_F3);
        QVERIFY(isAt(shown.view->search(), isBelow ? u"4 of 4"_s : u"2 of 4"_s));
        // These keys are not for the page.
        QVERIFY(!pageHeard(u"keydown f"_s) && !pageHeard(u"keydown F3"_s));
    }

    void ofEachTab()
    {
        const BrowserWindow *window = openPage();
        QVERIFY(window);
        PageSearch *first = searchOf(window);
        QVERIFY(first->begin());
        first->setWords(u"lemur"_s);
        QVERIFY(isAt(first, u"1 of 4"_s));

        press(window, Qt::Key_T, Qt::ControlModifier);
        PageSearch *second = searchOf(window);
        QVERIFY(second != first);
        // There is nothing to search in.
        press(window, Qt::Key_F, Qt::ControlModifier);
        QVERIFY(!second->isActive());
        QVERIFY(m_program->open(window, u"search.html"_s, u"Search"_s));
        press(window, Qt::Key_F, Qt::ControlModifier);
        QVERIFY(second->isActive());
        second->setWords(u"another"_s);
        QVERIFY(isAt(second, u"1 of 1"_s));

        press(window, Qt::Key_Tab, Qt::ControlModifier);
        QCOMPARE(searchOf(window), first);
        QCOMPARE(first->words(), u"lemur"_s);
        press(window, Qt::Key_F3);
        QVERIFY(isAt(first, u"2 of 4"_s));
        QVERIFY(isAt(second, u"1 of 1"_s));
    }

    void endsWithThePage()
    {
        const BrowserWindow *window = openPage();
        QVERIFY(window);
        PageView *view = Program::pageOf(window);
        PageSearch *search = view->search();
        QVERIFY(search->begin());
        search->setWords(u"lemur"_s);
        QVERIFY(isAt(search, u"1 of 4"_s));
        // A part of the same page.
        run(view, u"location.hash = 'far'"_s);
        QTRY_VERIFY(view->shownAddress().endsWith(u"#far"_s));
        QVERIFY(search->isActive());

        QVERIFY(m_program->open(window, u"strict.html"_s, u"Strict"_s));
        QVERIFY(!search->isActive());
        QVERIFY(search->words().isEmpty());
        view->goBack();
        QTRY_COMPARE_WITH_TIMEOUT(view->title(), u"Search"_s, patience);
        QTRY_VERIFY(!view->isLoading());
        QVERIFY(!search->isActive());
        QVERIFY(!hasMarks(window));

        QVERIFY(search->begin());
        search->setWords(u"lemur"_s);
        view->reload();
        QTRY_VERIFY_WITH_TIMEOUT(!search->isActive(), patience);
    }

    // Not behind a question, and back from the settings.
    void whatLiesOverThePage()
    {
        const BrowserWindow *window = openPage();
        QVERIFY(window);
        PageView *view = Program::pageOf(window);
        QVERIFY(Program::press(window, u"Settings"_s));
        const auto isOver = [&] {
            return Window(window->window())
                    .itemWith("text", u"Settings for Guest and No profile"_s);
        };
        QTRY_VERIFY(isOver());
        press(window, Qt::Key_F, Qt::ControlModifier);
        QVERIFY(view->search()->isActive());
        QTRY_VERIFY(!isOver());
        view->search()->end();

        run(view, u"alert('Well?')"_s);
        QTRY_COMPARE(view->dialogs()->kind(), PageDialogs::Kind::Alert);
        press(window, Qt::Key_F, Qt::ControlModifier);
        QVERIFY(!view->search()->isActive());
        view->dialogs()->accept();
    }

    // Nothing in the windows has the words any more.
    void wordsAreForgotten()
    {
        const QUuid home = m_program->addProfile(u"home"_s);
        QVERIFY(!home.isNull());
        const BrowserWindow *window = openPage(EntryKind::Profile, home);
        QVERIFY(window);
        const QString words = u"quagga"_s;
        QVERIFY(searchOf(window)->begin());
        searchOf(window)->setWords(words);
        QVERIFY(isAt(searchOf(window), u"0 of 0"_s));
        QVERIFY(!Holders(words).in(*m_program->windows).isEmpty());
        searchOf(window)->end();
        QCOMPARE(Holders(words).in(*m_program->windows), QStringList());

        QVERIFY(searchOf(window)->begin());
        searchOf(window)->setWords(words);
        press(window, Qt::Key_W, Qt::ControlModifier);
        QTRY_COMPARE(Holders(words).in(*m_program->windows), QStringList());

        QVERIFY(m_program->open(window, u"search.html"_s, u"Search"_s));
        QVERIFY(searchOf(window)->begin());
        searchOf(window)->setWords(words);
        m_program->windows->sessions()->lockAll(ProfileSession::LockReason::Kid);
        QVERIFY(m_program->allLock());
        QCOMPARE(Holders(words).in(*m_program->windows), QStringList());
    }

private:
    Engine &m_engine;
    std::unique_ptr<Program> m_program;
};

WAKABA_BROWSER_TEST_MAIN(TestSearching)
#include "tst_searching.moc"
