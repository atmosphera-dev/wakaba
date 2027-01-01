// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// The page and its source side by side, in the real window with real pages.

#include "pointing.h"
#include "windowfortests.h"
#include "sourcetext.h"
#include "untrustedserver.h"

#include "livepage.h"
#include "pageview.h"
#include "rowview.h"
#include "sourcemodel.h"
#include "stylemodel.h"

#include <QRegularExpression>
#include <QSignalSpy>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <memory>
#include <thread>
#include <utility>

using namespace wakaba;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace {

// The places in every window, beside the book: Theme.profileColumn.
constexpr int bar = 68;

const QColor outlineGreen(0x12, 0x67, 0x46);

class Book : public Browser
{
public:
    Book(Engine &engine, const QUrl &address, const QSize &size = {1200, 700})
        : Browser(engine, address, size)
    {
        page = window->property("view").value<PageView *>();
        list = itemNamed(u"sourceLines"_s);
        rows = list ? list->findChild<RowView *>() : nullptr;
        if (!page || !rows)
            qFatal("The window has no page or no source");
    }

    LivePage *live() const { return window->property("livePage").value<LivePage *>(); }
    SourceModel *source() const
    {
        return live() ? qobject_cast<SourceModel *>(live()->sourceModel()) : nullptr;
    }
    StyleModel *styles() const { return qobject_cast<StyleModel *>(live()->stylesModel()); }
    QString sourceTextNow() const { return source() ? sourceText(source()->rows()) : QString(); }

    // The text of a row, without its indent.
    QString rowText(int row) const { return sourceText({source()->rows().value(row)}).trimmed(); }
    // The first row with this text in it, or -1.
    int rowWith(const QString &text) const
    {
        for (int row = 0; row < source()->rowCount(); ++row) {
            if (rowText(row).contains(text))
                return row;
        }
        return -1;
    }
    int nodeWith(const QString &text) const
    {
        return source()->rows().value(rowWith(text)).element;
    }
    QString pointedText() const
    {
        const int row = source()->firstRow(live()->pointedNode());
        return row < 0 ? QString() : rowText(row);
    }

    // Whether the page has told about the element that is lit in the source. Until then the
    // outline is still where the one before it was.
    bool hasPageAnswered() const
    {
        static const QRegularExpression firstTag(u"<([\\w-]+)"_s);
        const QString tag = firstTag.match(pointedText()).captured(1);
        return !tag.isEmpty() && styles()->label() == tag;
    }

    void openFold(const QString &text) const
    {
        source()->toggleFold(source()->rows().value(rowWith(text)).foldId);
    }

    // Whether it can be seen or not.
    QQuickItem *itemNamed(const QString &name) const
    {
        return find(window->contentItem(),
                    [&](QQuickItem *item) { return item->objectName() == name; });
    }
    QQuickItem *itemOfType(const char *type) const
    {
        return find(window->contentItem(),
                    [&](QQuickItem *item) { return item->isVisible() && item->inherits(type); });
    }
    QQuickItem *itemWith(const char *property, const QVariant &value) const
    {
        return find(window->contentItem(), [&](QQuickItem *item) {
            return item->isVisible() && item->property(property) == value;
        });
    }
    // A model update can rebuild these rows between events.
    QColor colorShown(const QString &property) const
    {
        const QQuickItem *row = itemWith("name", property);
        return row ? row->property("swatch").value<QColor>() : QColor();
    }
    // The button that takes back the change of a style, if there is one.
    QQuickItem *undoOf(const QString &property) const
    {
        QQuickItem *row = itemWith("name", property);
        return row ? find(row,
                          [](QQuickItem *item) {
                              return item->isVisible() && item->property("text") == u"Undo"_s;
                          })
                   : nullptr;
    }
    // The line between the element and its source, if it is shown.
    QQuickItem *joiningLine() const { return itemWith("objectName", u"joiningLine"_s); }
    QQuickItem *addressField() const
    {
        return find(window->contentItem(), [](QQuickItem *item) {
            return item->isVisible() && item->inherits("QQuickTextField");
        });
    }
    // The strip that is left of the source while it is folded away.
    QQuickItem *foldedSource() const { return itemWith("objectName", u"foldedSource"_s); }
    // The item that shows this row of the source, if it is on screen.
    QQuickItem *rowItem(int row) const { return rows->itemAt(row); }

    // Whether the CSS part is there and the source has made room for it.
    bool hasRoomForStyles() const
    {
        const QQuickItem *number = itemWith("label", u"Drag font size"_s);
        return number && list->mapToScene({0, list->height()}).y() <= number->mapToScene({}).y();
    }

    // Where the number of the font size is, once it doesn't move any more.
    QPointF fontSizePlace() const
    {
        QPointF place;
        (void)QTest::qWaitFor([&] {
            QTest::qWait(100);
            const QQuickItem *number = itemWith("label", u"Drag font size"_s);
            const QPointF now =
                    number ? number->mapToScene(number->boundingRect().center()) : QPointF();
            return std::exchange(place, now) == now && !now.isNull();
        });
        return place;
    }

    // Scrolls the source, if needed, until this row can be seen.
    void showRow(int row) const
    {
        QMetaObject::invokeMethod(list, "show", row);
        // RowView creates visible delegates at polish, not during a Flickable scroll.
        rows->ensurePolished();
    }
    // A place on the text of a row.
    QPoint rowPoint(int row) const { return rowItem(row)->mapToScene(QPointF(60, 10)).toPoint(); }

    QPointF scenePoint(const QPointF &onPage) const { return page->mapToScene(onPage); }
    // Long enough for a mouse that rests on its way, also when the computer is busy.
    static constexpr int rest = 800;

    // Points at the page and rests there, until the condition holds. The desktop's own mouse
    // may be over the window as well.
    template <typename Condition>
    bool pointAtPage(const QPointF &place, Condition condition) const
    {
        const QPoint point = scenePoint(place).toPoint();
        int tries = 0;
        return QTest::qWaitFor(
                [&] {
                    // The page may hear only of the last place, so that is another one each time.
                    QTest::mouseMove(window, point + QPoint(tries % 2, 0));
                    QTest::mouseMove(window, point + QPoint(++tries % 2, 0));
                    return QTest::qWaitFor(condition, rest);
                },
                10000);
    }
    template <typename Condition>
    bool pointAtRow(int row, Condition condition) const
    {
        return pointAt([row] { return row; }, condition);
    }
    // At the first row with this text. The source is read again while a page arrives, and has no
    // rows for a moment.
    template <typename Condition>
    bool pointAtText(const QString &text, Condition condition) const
    {
        return pointAt([&] { return rowWith(text); }, condition);
    }
    template <typename Row, typename Condition>
    bool pointAt(Row rowNow, Condition condition) const
    {
        int tries = 0;
        return QTest::qWaitFor(
                [&] {
                    const int row = rowNow();
                    if (row < 0)
                        return false;
                    showRow(row);
                    // A source that was just opened has no rows on screen yet.
                    if (!rowItem(row))
                        return false;
                    const QPoint point = rowPoint(row);
                    QTest::mouseMove(window, point + QPoint(tries % 2, 0));
                    QTest::mouseMove(window, point + QPoint(++tries % 2, 0));
                    return QTest::qWaitFor(condition, rest);
                },
                10000);
    }

    // The box of everything with this color in the page, in its own coordinates.
    QRectF boxOfColor(const QColor &color) const
    {
        const QImage picture = window->grabWindow();
        const double scale = window->effectiveDevicePixelRatio();
        const QRect area =
                QRectF(page->mapToScene(QPointF()) * scale, page->size() * scale).toRect()
                & picture.rect();
        QRect box;
        for (int y = area.top(); y <= area.bottom(); ++y) {
            for (int x = area.left(); x <= area.right(); ++x) {
                if (picture.pixelColor(x, y) == color)
                    box |= QRect(x, y, 1, 1);
            }
        }
        return {(QPointF(box.topLeft()) / scale) - page->mapToScene(QPointF()),
                QSizeF(box.size()) / scale};
    }

    PageView *page = nullptr;
    QQuickItem *list = nullptr;
    RowView *rows = nullptr;

private:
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

bool isClose(const QRectF &a, const QRectF &b, double distance)
{
    return std::abs(a.left() - b.left()) <= distance && std::abs(a.top() - b.top()) <= distance
            && std::abs(a.right() - b.right()) <= distance
            && std::abs(a.bottom() - b.bottom()) <= distance;
}

} // namespace

#define VERIFY_CLOSE(a, b, distance)  \
    QVERIFY2(isClose(a, b, distance), \
             qPrintable(QDebug::toString(a) + u" is not close to "_s + QDebug::toString(b)))

class TestOpenBook : public QObject
{
    Q_OBJECT

public:
    explicit TestOpenBook(Engine &engine) : m_engine(engine) { }

private:
    Engine &m_engine;
    PageServer m_server;

    // Opens a page and waits until it is shown and its source is there.
    std::unique_ptr<Book> open(const QString &name, const QString &expectedSource,
                               const QSize &size = {1200, 700})
    {
        auto book = std::make_unique<Book>(m_engine, m_server.address(name), size);
        const bool ready =
                QTest::qWaitForWindowActive(book->window)
                && QTest::qWaitFor([&] { return book->sourceTextNow().contains(expectedSource); },
                                   15000)
                && QTest::qWaitFor(
                        [&] {
                            return book->live()->pointedNode() != 0 || !book->page->isLoading();
                        },
                        15000);
        // A page takes no clicks before it was seen.
        const auto shown = [&] {
            const QImage picture = book->window->grabWindow();
            const double scale = book->window->effectiveDevicePixelRatio();
            const QPoint corner = (book->scenePoint({3, 3}) * scale).toPoint();
            return picture.pixelColor(corner) != QColor(Qt::white) || name != u"volcano.html";
        };
        return ready && QTest::qWaitFor(shown, 15000) ? std::move(book) : nullptr;
    }
    // Opens a page with something pink on it, and waits until it can be used.
    std::unique_ptr<Book> openPink(const QString &name, const QString &expectedSource)
    {
        auto book = open(name, expectedSource);
        const bool shown =
                book
                && QTest::qWaitFor(
                        [&] { return !book->boxOfColor(QColor(0xff, 0xd0, 0xd0)).isEmpty(); },
                        15000);
        return shown ? std::move(book) : nullptr;
    }
    std::unique_ptr<Book> openPointing() { return openPink(u"pointing.html"_s, u"Heading"_s); }

    static QPoint centerOf(const QQuickItem *item)
    {
        return item->mapToScene(item->boundingRect().center()).toPoint();
    }

    // Clicks on what this part of the source shows on the page.
    static void clickOnPage(const Book &book, const QString &text)
    {
        // Rows move down while the page is still arriving.
        QTRY_VERIFY2(book.rowWith(text) >= 0 && !book.page->isLoading(),
                     qPrintable(book.sourceTextNow()));
        const int link = book.rowWith(text);
        QVERIFY(book.pointAtRow(
                link, [&] { return book.pointedText().contains(text) && book.hasPageAnswered(); }));
        QTest::mouseClick(book.window, Qt::LeftButton, {},
                          book.scenePoint(book.live()->pointedBox().center()).toPoint());
    }

    // Presses the mouse on the number of the font size.
    static QPoint pressFontSize(const Book &book)
    {
        if (!QTest::qWaitFor([&] { return book.hasRoomForStyles(); }))
            return {};
        const QPoint place = book.fontSizePlace().toPoint();
        QTest::mouseMove(book.window, place);
        QTest::mousePress(book.window, Qt::LeftButton, {}, place);
        return place;
    }
    static void drag(const Book &book, QPoint place, int distance)
    {
        for (int step = 1; step <= std::abs(distance); ++step)
            QTest::mouseMove(book.window, place + QPoint(distance > 0 ? step : -step, 0));
    }
    // QTest::wheelEvent() misses its place when the window is scaled.
    static void scroll(const Book &book, const QPointF &place, QPoint angle, QPoint pixels = {})
    {
        QWheelEvent event(place, book.window->mapToGlobal(place), pixels, angle, Qt::NoButton,
                          Qt::NoModifier, Qt::NoScrollPhase, false);
        event.setTimestamp(quint64(std::chrono::duration_cast<std::chrono::milliseconds>(
                                           std::chrono::steady_clock::now().time_since_epoch())
                                           .count()));
        QCoreApplication::sendEvent(book.window, &event);
    }
    // Clicks before this letter of a row with this text. All letters are ten pixels wide.
    static void clickInRow(const Book &book, const QString &text, int letter)
    {
        // The last rows may still be arriving.
        QTRY_VERIFY2(book.rowWith(text) >= 0, qPrintable(book.sourceTextNow()));
        const int row = book.rowWith(text);
        book.showRow(row);
        QQuickItem *item = book.rowItem(row);
        QVERIFY(item);
        const int indent = book.source()->rows().at(row).indent;
        const QPoint place =
                item->mapToScene(QPointF(18 + 18 * indent + 10 * letter + 2, 14)).toPoint();
        QTest::mouseMove(book.window, place);
        QTest::mouseClick(book.window, Qt::LeftButton, {}, place);
        QTRY_VERIFY(book.source()->isEditing());
    }
    static void type(const Book &book, const QString &text)
    {
        for (const QChar letter : text)
            QTest::keyClick(book.window, letter.toLatin1());
    }
    // What the page itself says about its first element of a kind, like "h1.textContent".
    QString textInPage(const Book &book, const QString &expression)
    {
        static int number = 0;
        const QString mark = u"answer %1:"_s.arg(++number);
        run(book.page,
            u"fetch('/say?' + encodeURIComponent('%1' + document.querySelector('%2').%3))"_s.arg(
                    mark, expression.section(u'.', 0, 0), expression.section(u'.', 1)));
        QStringList answers;
        (void)QTest::qWaitFor([&] {
            answers = m_server.said().filter(mark);
            return !answers.isEmpty();
        });
        return answers.isEmpty() ? u"no answer"_s : answers.first().sliced(mark.size());
    }
    static bool pointAtHeading(const Book &book)
    {
        return book.pointAtPage({100, 40}, [&] { return book.styles()->label() == u"h1"_s; });
    }

    // Moves the mouse as a hand does: without stopping, at 1000 pixels a second, and also
    // while this thread is busy drawing. False when the computer was too busy for that, so
    // that the hand did stop somewhere.
    static bool moveTo(const Book &book, QPointF from, QPointF to)
    {
        using Clock = std::chrono::steady_clock;
        struct Way
        {
            int arrived = 0;
            Clock::duration longestDelay{};
        };
        const auto way = std::make_shared<Way>();
        std::atomic<Clock::duration> longestPause{};
        const int steps = int(QLineF(from, to).length() / 8);
        {
            const std::jthread hand([&, way, window = book.window] {
                auto last = Clock::now();
                for (int step = 1; step <= steps; ++step) {
                    std::this_thread::sleep_for(8ms);
                    const auto now = Clock::now();
                    longestPause = std::max(longestPause.load(), now - std::exchange(last, now));
                    const QPoint place = (from + (to - from) * step / steps).toPoint();
                    QMetaObject::invokeMethod(qApp, [way, window, place, now] {
                        way->longestDelay = std::max(way->longestDelay, Clock::now() - now);
                        QTest::mouseMove(window, place);
                        ++way->arrived;
                    });
                }
            });
            if (!QTest::qWaitFor([&] { return way->arrived == steps; }, 20000))
                return false;
        }
        return longestPause.load() < 80ms && way->longestDelay < 500ms;
    }

    // What is pointed at one after the other, from pointing at the title until the mouse
    // has been still for a while after its way.
    // It can stop at each place for some time.
    static QStringList pointedOnTheWay(const Book &book, const QList<QPointF> &places, int rest = 0)
    {
        for (int attempt = 0; attempt < 20; ++attempt) {
            if (!pointAtTitle(book))
                break;
            QStringList pointed;
            const auto noted = connect(book.live(), &LivePage::pointedNodeChanged, book.window,
                                       [&] { pointed << book.pointedText(); });
            bool smooth = true;
            for (int i = 1; i < places.size(); ++i) {
                smooth = moveTo(book, places.at(i - 1), places.at(i)) && smooth;
                QTest::qWait(rest);
            }
            // On the way to the CSS part, it takes this long until a stop means something.
            QTest::qWait(pointing::stylesRest + 1000ms);
            disconnect(noted);
            if (smooth)
                return pointed;
        }
        return {u"the way was never smooth"_s};
    }
    static bool pointAtTitle(const Book &book)
    {
        // The styles follow a moment later, and may still be those of an earlier title.
        return book.pointAtPage({100, 110}, [&] {
            return book.pointedText().startsWith(u"<h1") && book.styles()->label() == u"h1"_s;
        });
    }

private slots:
    void init() { m_server.clear(); }

    void sourceOfAPage()
    {
        const auto book = open(u"volcano.html"_s, u"</body>"_s);
        QVERIFY(book);
        const QString expected =
                u"[+ Show comment]\n"
                "[+ Show <head> page information]\n"
                "<body>\n"
                "  <article>\n"
                "    <header>Fieldbook</header>\n"
                "    <h1>How volcanoes form</h1>\n"
                "    <p>Deep below our feet, rock can get hot enough to melt. What "
                "happens when that melted rock finds a way to the surface?</p>\n"
                "    [+ Show <svg> picture code]\n"
                "    <h2>From magma to lava</h2>\n"
                "    <p>Below ground, melted rock is called magma. When it flows "
                "out of a volcano, we call it lava.</p>\n"
                "  </article>\n"
                "  [+ Show <script> program code]\n"
                "</body>\n"_s;
        QCOMPARE(book->sourceTextNow(), expected);

        // The page's own script changes it.
        QTest::mouseClick(book->window, Qt::LeftButton, {}, book->scenePoint({300, 20}).toPoint());
        QTest::keyClick(book->window, Qt::Key_N);
        QTRY_VERIFY(book->sourceTextNow().contains(
                u"</h1>\n    <p>\n      New: \n      <b>hot</b>\n    </p>\n"_s));
        QTest::keyClick(book->window, Qt::Key_R);
        QTRY_VERIFY(!book->sourceTextNow().contains(u"From magma to lava"_s));
        QTest::keyClick(book->window, Qt::Key_T);
        QTRY_VERIFY(book->sourceTextNow().contains(u"<h1>Changed</h1>"_s));
    }

    void pointing_data()
    {
        QTest::addColumn<QPointF>("place");
        QTest::addColumn<QStringList>("folds");
        QTest::addColumn<QString>("source");
        QTest::addColumn<QRectF>("box");

        const QStringList none;
        QTest::newRow("heading") << QPointF(100, 40) << none << u"<h1 "_s
                                 << QRectF(20, 20, 200, 40);
        QTest::newRow("paragraph")
                << QPointF(200, 110) << none << u"<p>"_s << QRectF(20, 80, 200, 40);
        QTest::newRow("link in text") << QPointF(115, 90) << none << u"<a "_s << QRectF();
        QTest::newRow("picture") << QPointF(120, 170) << none << u"[+ Show <svg> picture code]"_s
                                 << QRectF(20, 140, 200, 60);
        QTest::newRow("part of an opened picture")
                << QPointF(120, 170) << QStringList{u"Show <svg>"_s} << u"<circle "_s
                << QRectF(100, 150, 40, 40);
        QTest::newRow("frame") << QPointF(80, 250) << none << u"<iframe "_s
                               << QRectF(20, 220, 200, 80);
        // The frame has a border of 3 and a padding of 5.
        QTest::newRow("inside an opened frame")
                << QPointF(80, 250) << QStringList{u"page inside <iframe>"_s} << u"<b>framed</b>"_s
                << QRectF(38, 238, 100, 30);
        QTest::newRow("in a shadow root")
                << QPointF(100, 340) << none << u"<i style"_s << QRectF(20, 320, 200, 40);
    }
    void pointing()
    {
        QFETCH(QPointF, place);
        QFETCH(QStringList, folds);
        QFETCH(QString, source);
        QFETCH(QRectF, box);
        const auto book = openPointing();
        QVERIFY(book);
        QTRY_VERIFY(book->rowWith(u"page inside <iframe>"_s) >= 0);
        for (const QString &fold : folds)
            book->openFold(fold);

        // From the page to the source.
        QVERIFY2(book->pointAtPage(place,
                                   [&] {
                                       return book->pointedText().startsWith(source)
                                               && book->hasPageAnswered();
                                   }),
                 qPrintable(book->pointedText()));
        const int node = book->live()->pointedNode();
        if (!box.isEmpty())
            VERIFY_CLOSE(book->live()->pointedBox(), box, 0.5);
        const QRectF pointed = book->live()->pointedBox();
        // The row is lit, and the line goes from one to the other.
        QTRY_VERIFY(book->joiningLine());
        QTRY_VERIFY(book->rowItem(book->rowWith(source))->property("inMatch").toBool());

        // Something else, and then from the source to the page.
        QVERIFY(book->pointAtPage({400, 400}, [&] { return book->live()->pointedNode() != node; }));
        QVERIFY(book->pointAtRow(book->rowWith(source), [&] {
            return book->live()->pointedNode() == node && book->live()->pointedBox() == pointed;
        }));
    }

    // A mouse can arrive without a movement on the page itself.
    void jumpingOntoAnElement()
    {
        const auto book = open(u"volcano.html"_s, u"</body>"_s);
        QVERIFY(book);
        const auto jumpTo = [&](const QPointF &place) {
            QTest::mouseMove(book->window, {5, 5});
            QTest::qWait(200);
            QTest::mouseMove(book->window, book->scenePoint(place).toPoint());
        };
        QVERIFY(book->pointAtPage({100, 40}, [&] { return !book->styles()->label().isEmpty(); }));
        jumpTo({100, 110});
        QTRY_COMPARE(book->styles()->label(), u"h1"_s);
        jumpTo({100, 200});
        QTRY_COMPARE(book->styles()->label(), u"p"_s);
    }

    void outlineIsWhereTheElementIs()
    {
        const auto book = openPointing();
        QVERIFY(book);
        const QColor pink(0xff, 0xd0, 0xd0);
        const auto check = [&](const char *what) {
            QTRY_VERIFY2(isClose(book->live()->pointedBox(), book->boxOfColor(pink), 1), what);
            // The outline is two pixels wide and goes around at a distance of seven.
            const QRectF box = book->live()->pointedBox();
            const QPointF onOutline(box.center().x(), box.bottom() + 8);
            const double scale = book->window->effectiveDevicePixelRatio();
            const QPoint place = (book->scenePoint(onOutline) * scale).toPoint();
            QTRY_COMPARE(book->window->grabWindow().pixelColor(place), outlineGreen);
        };
        QVERIFY(pointAtHeading(*book));
        check("at first");

        scroll(*book, book->scenePoint({100, 45}), {}, {0, -10});
        QTRY_COMPARE(book->live()->pointedBox().top(), 10);
        check("scrolled");
        book->page->setZoom(1.5);
        QTRY_VERIFY(book->live()->pointedBox().width() > 290);
        check("zoomed");

        const double width = book->page->width();
        QQuickItem *fold = book->itemWith("step", 16.0);
        QVERIFY(fold);
        const QPoint grip = fold->mapToScene(fold->boundingRect().center()).toPoint();
        QTest::mousePress(book->window, Qt::LeftButton, {}, grip);
        QTest::mouseMove(book->window, grip + QPoint(-60, 0));
        QTest::mouseMove(book->window, grip + QPoint(-120, 0));
        QTest::mouseRelease(book->window, Qt::LeftButton, {}, grip + QPoint(-120, 0));
        QTRY_VERIFY(std::abs(book->page->width() - (width - 120)) <= 1);
        check("after moving the fold");
        book->resize({1000, 600});
        QTRY_COMPARE(book->window->width(), 1000);
        check("after resizing");
    }

    // The source of this element starts far below and goes on for longer than fits, as in
    // a Wikipedia article.
    void longElement()
    {
        const auto book = open(u"deep.html"_s, u"word59"_s, {1440, 900});
        QVERIFY(book);
        const auto isPointed = [&] { return book->pointedText().startsWith(u"<p"); };
        QVERIFY(book->pointAtPage({22, 172}, isPointed));
        QTRY_VERIFY(book->hasRoomForStyles());

        // It can be read: it starts a quarter down.
        const auto offset = [&] { return book->list->property("contentY").toDouble(); };
        const int first = book->source()->firstRow(book->live()->pointedNode());
        const auto top = [&] {
            const QQuickItem *row = book->rowItem(first);
            return row ? row->y() - offset() : -1;
        };
        QTRY_VERIFY2(std::abs(top() - book->list->height() / 4) < 2,
                     qPrintable(QString::number(top())));

        // The line ends in the middle of what is lit and visible, and is drawn there.
        const QQuickItem *line = nullptr;
        QTRY_VERIFY(line = book->joiningLine());
        const auto end = [&] { return line->mapToScene(line->property("end").toPointF()); };
        const double listTop = book->list->mapToScene({}).y();
        const double middle = listTop + (top() + book->list->height()) / 2;
        QTRY_VERIFY2(std::abs(end().y() - middle) < 2, qPrintable(QString::number(end().y())));
        const QPointF start = line->mapToScene(line->property("start").toPointF());
        QTRY_COMPARE(pixel(*book, end().x() - 3, end().y()), outlineGreen);
        QTRY_COMPARE(pixel(*book, start.x() + 3, start.y()), outlineGreen);

        // What has no color says so, and can get one.
        constexpr int background = 2;
        const auto shown = [&] {
            return book->styles()->data(book->styles()->index(background), StyleModel::ValueRole);
        };
        QTRY_COMPARE(shown().toString(), u"transparent"_s);
        QTRY_VERIFY(book->itemWith("text", u"transparent"_s));
        const QPointF besideText = book->scenePoint({book->live()->pointedBox().right() - 2, 160});
        QCOMPARE(pixel(*book, besideText.x(), besideText.y()), QColor(Qt::white));
        book->styles()->setColor(background, u"#336699"_s);
        QTRY_COMPARE(pixel(*book, besideText.x(), besideText.y()), QColor(0x33, 0x66, 0x99));
        QTRY_COMPARE(shown().toString(), u"#336699"_s);

        // Pointing at it once more, when it already is well in view, moves nothing.
        const double before = offset();
        QVERIFY(book->pointAtPage({700, 160}, [&] { return isPointed(); }));
        QTest::qWait(300);
        QCOMPARE(offset(), before);
    }

    void elementOutOfView()
    {
        const auto book = openPointing();
        QVERIFY(book);
        QVERIFY(pointAtHeading(*book));
        QTRY_VERIFY(book->joiningLine());
        // Pointing in the source keeps the element when the page is scrolled then.
        const int heading = book->rowWith(u"<h1 "_s);
        QVERIFY(book->pointAtRow(heading,
                                 [&] { return book->pointedText().startsWith(u"<h1 "_s); }));
        scroll(*book, book->scenePoint({600, 400}), {0, -960});
        QTRY_VERIFY(!book->joiningLine());
    }

    void draggingANumber_data()
    {
        QTest::addColumn<QString>("page");
        QTest::addColumn<QString>("before");
        QTest::addColumn<QString>("after");
        QTest::addColumn<int>("from");

        QTest::newRow("volcano") << u"volcano.html"_s << u"<h1>How volcanoes form</h1>"_s
                                 << u"<h1 style=\"font-size: 76px;\">How volcanoes form</h1>"_s
                                 << 48;
        QTest::newRow("strict page") << u"strict.html"_s << u"<h1>Strict</h1>"_s
                                     << u"<h1 style=\"font-size: 76px;\">Strict</h1>"_s << 48;
        QTest::newRow("with a style of its own")
                << u"pointing.html"_s
                << u"<h1 style=\"COLOR:#203040 ;;  font-size : 30px\">Heading</h1>"_s << QString()
                << 30;
    }
    void draggingANumber()
    {
        QFETCH(QString, page);
        QFETCH(QString, before);
        QFETCH(QString, after);
        QFETCH(int, from);
        const auto book = open(page, before);
        QVERIFY(book);
        QVERIFY(book->pointAtPage({100, 110}, [&] { return book->styles()->label() == u"h1"_s; })
                || pointAtHeading(*book));
        const auto size = [&](StyleModel::Role role) {
            return book->styles()->data(book->styles()->index(0), role);
        };
        QTRY_COMPARE(size(StyleModel::NumberRole).toInt(), from);
        const QImage picture = book->window->grabWindow();
        const double height = book->live()->pointedBox().height();

        const QPoint place = pressFontSize(*book);
        QVERIFY(!place.isNull());
        drag(*book, place, 76 - from);
        QTest::mouseRelease(book->window, Qt::LeftButton, {}, place + QPoint(76 - from, 0));
        QTRY_COMPARE(size(StyleModel::NumberRole).toInt(), 76);
        QCOMPARE(size(StyleModel::PreviousRole).toString(), QString::number(from) + u"px"_s);
        if (!after.isEmpty())
            QTRY_VERIFY2(book->rowWith(after) >= 0, qPrintable(book->sourceTextNow()));
        else
            QTRY_VERIFY(book->pointedText().contains(u"76px"_s));
        if (page != u"pointing.html")
            QTRY_VERIFY(book->live()->pointedBox().height() > height + 20);
        QTRY_VERIFY(book->window->grabWindow() != picture);

        QQuickItem *undo = book->undoOf(u"font-size"_s);
        QVERIFY(undo);
        QTest::mouseClick(book->window, Qt::LeftButton, {},
                          undo->mapToScene(undo->boundingRect().center()).toPoint());
        QTRY_VERIFY2(book->rowWith(before) >= 0, qPrintable(book->sourceTextNow()));
        QTRY_COMPARE(size(StyleModel::NumberRole).toInt(), from);
        QCOMPARE(size(StyleModel::PreviousRole).toString(), QString());
        QTRY_COMPARE(book->live()->pointedBox().height(), height);
    }

    void wayFromTheElementToItsNumber_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("small window") << QSize(1200, 700);
        QTest::newRow("usual window") << QSize(1440, 900);
    }
    void wayFromTheElementToItsNumber()
    {
        QFETCH(QSize, size);
        const auto book = open(u"volcano.html"_s, u"</body>"_s, size);
        QVERIFY(book);
        QVERIFY(pointAtTitle(*book));
        QTRY_VERIFY(book->hasRoomForStyles());
        const int heading = book->live()->pointedNode();
        const QPointF start = book->scenePoint({101, 110});
        const QPointF end = book->fontSizePlace();

        // Across the paragraph, the picture and lines of the source.
        QCOMPARE(pointedOnTheWay(*book, {start, end}), QStringList());
        QCOMPARE(book->live()->pointedNode(), heading);
        QCOMPARE(book->styles()->label(), u"h1"_s);

        // Also with a stop halfway, as long as a kid needs to look where the number is.
        const QPointF half = (start + end) / 2;
        for (const int rest : {500, 1200})
            QCOMPARE(pointedOnTheWay(*book, {start, half, end}, rest), QStringList());

        // Stopping on the picture means the picture, and nothing before it.
        const QRectF titleBox = book->live()->pointedBox();
        // The line lights up at once, but the box comes from the page.
        QVERIFY(book->pointAtRow(book->rowWith(u"<svg>"_s), [&] {
            const QRectF box = book->live()->pointedBox();
            return box.top() > titleBox.bottom() && box.height() > 100;
        }));
        const QRectF box = book->live()->pointedBox();
        const double height = book->scenePoint({0, box.top() + box.height() / 4}).y();
        const QPointF picture =
                start + (end - start) * (height - start.y()) / (end.y() - start.y());
        QVERIFY(box.contains(book->page->mapFromScene(picture)));
        const QStringList onlyPicture{u"[+ Show <svg> picture code]"_s};
        QCOMPARE(pointedOnTheWay(*book, {start, picture}), onlyPicture);
        // So does turning away there.
        QCOMPARE(pointedOnTheWay(*book, {start, picture, picture - QPointF(150, 0)}), onlyPicture);

        // The number at the end of the way does what it should.
        QCOMPARE(pointedOnTheWay(*book, {start, end}), QStringList());
        const QPoint place = pressFontSize(*book);
        drag(*book, place, 5);
        QTest::mouseRelease(book->window, Qt::LeftButton, {}, place + QPoint(5, 0));
        QTRY_VERIFY(book->rowWith(u"font-size: 53px"_s) >= 0);
    }

    // To the lines of the element and back, across other elements and other lines.
    void wayFromTheElementToItsSource()
    {
        const auto book = open(u"volcano.html"_s, u"</body>"_s, {1440, 900});
        QVERIFY(book);
        QVERIFY(pointAtTitle(*book));
        QTRY_VERIFY(book->hasRoomForStyles());
        const int heading = book->live()->pointedNode();
        const QPointF start = book->scenePoint({101, 110});
        const QPointF end = book->rowPoint(book->rowWith(u"<h1"_s));
        const QPointF bend = (start + end) / 2 + QPointF(0, 30);
        const QStringList nothingElse;

        QCOMPARE(pointedOnTheWay(*book, {start, end}), nothingElse);
        QCOMPARE(pointedOnTheWay(*book, {start, bend, end}), nothingElse);
        // It has rested there, so the way back starts from the source.
        QCOMPARE(pointedOnTheWay(*book, {start, end, start}), nothingElse);
        QCOMPARE(book->live()->pointedNode(), heading);
        QCOMPARE(book->styles()->label(), u"h1"_s);

        // Leaving the way on purpose chooses what is there, and nothing on the way.
        const QPointF paragraph = book->scenePoint({300, 200});
        QCOMPARE(pointedOnTheWay(*book, {start, bend, paragraph}).size(), 1);
        QCOMPARE(book->styles()->label(), u"p"_s);
        const QPointF line = book->rowPoint(book->rowWith(u"<header>"_s));
        QCOMPARE(pointedOnTheWay(*book, {start, end, line}),
                 QStringList{u"<header>Fieldbook</header>"_s});
    }

    // As the table of contents of a Wikipedia article: it has a place, but isn't shown.
    void hiddenElement()
    {
        const auto book = open(u"menu.html"_s, u"Etymology"_s);
        QVERIFY(book);
        const auto note = [&] {
            return book->itemWith("text", u"Not visible on the page right now"_s);
        };
        const auto isOutlined = [&] { return !book->boxOfColor(outlineGreen).isEmpty(); };
        const int entry = book->rowWith(u"Etymology"_s);
        QVERIFY(book->pointAtRow(entry, [&] { return note() != nullptr; }));
        QVERIFY(book->pointedText().contains(u"Etymology"_s));
        QVERIFY(!book->joiningLine());
        QVERIFY(!isOutlined());
        // A click tries to show it, which doesn't help here.
        QTest::mouseClick(book->window, Qt::LeftButton, {}, book->rowPoint(entry));
        QTest::qWait(500);
        QVERIFY(note());
        QVERIFY(!book->joiningLine());

        // What is only further down gets the same note, until it is clicked. The clicked line
        // is kept until the mouse leaves the source.
        QVERIFY(book->pointAtPage({100, 30}, [&] { return book->styles()->label() == u"h1"_s; }));
        const int last = book->rowWith(u"Further down"_s);
        QVERIFY(book->pointAtRow(
                last, [&] { return book->pointedText().contains(u"Further down"_s) && note(); }));
        QTest::mouseClick(book->window, Qt::LeftButton, {}, book->rowPoint(last));
        QTRY_VERIFY(!note());
        QTRY_VERIFY(book->joiningLine());
        QTRY_VERIFY(isOutlined());
    }

    void foldedSource()
    {
        const auto book = open(u"volcano.html"_s, u"</body>"_s);
        QVERIFY(book);
        QVERIFY(pointAtTitle(*book));
        QTRY_VERIFY(book->joiningLine());
        const double width = book->page->width();
        const auto isOutlined = [&] { return !book->boxOfColor(outlineGreen).isEmpty(); };
        QTRY_VERIFY(isOutlined());

        // Beside the page, there is no button for it.
        QVERIFY(!book->itemWith("label", u"Close source"_s));
        QVERIFY(closeSource(book->window));
        const QQuickItem *strip = nullptr;
        QTRY_VERIFY(strip = book->foldedSource());
        QCOMPARE(strip->property("glimpse"), u"<h1>How volcanoes form</h1>"_s);
        // The page has the whole width, and is an ordinary page.
        QTRY_COMPARE(book->page->width(), book->window->width() - bar);
        QVERIFY(!book->joiningLine());
        QVERIFY(!isOutlined());

        QTest::mouseClick(book->window, Qt::LeftButton, {}, centerOf(strip));
        QTRY_COMPARE(book->page->width(), width);
        QVERIFY(pointAtTitle(*book));
        QTRY_VERIFY(book->joiningLine());
        QTRY_VERIFY(isOutlined());
    }

    // The fold can go far to the right. The source keeps a tenth, with the tag that belongs to
    // the element under the mouse, and gets its room back.
    void onlyTags()
    {
        const auto book = open(u"volcano.html"_s, u"</body>"_s, {1440, 900});
        QVERIFY(book);
        const double all = book->window->width() - bar - 10;
        QTRY_VERIFY(std::abs(book->page->width() - all * 0.6) < 2);
        const auto fold = [&] {
            return QPoint(int(book->scenePoint({book->page->width(), 0}).x()) + 5, 500);
        };
        QTest::mousePress(book->window, Qt::LeftButton, {}, fold());
        for (const int x : {1000, 1200, 1430})
            QTest::mouseMove(book->window, QPoint(x, 500));
        QTest::mouseRelease(book->window, Qt::LeftButton, {}, QPoint(1430, 500));
        QTRY_VERIFY(std::abs(book->page->width() - all * 0.9) < 2);
        QTRY_VERIFY(book->itemWith("objectName", u"sourceTags"_s));
        QVERIFY(!book->list->isVisible());
        const auto lit = [&] {
            const QQuickItem *tag = book->itemWith("isMatch", true);
            return tag ? tag->property("tag").toString() : QString();
        };
        QVERIFY(book->pointAtPage({100, 110}, [&] { return lit() == u"<h1>"_s; }));
        QTRY_VERIFY(book->joiningLine());

        // The second click of two on the fold.
        QTest::mouseDClick(book->window, Qt::LeftButton, {}, fold());
        QTRY_VERIFY(std::abs(book->page->width() - all * 0.6) < 2);
        QTRY_VERIFY(book->list->isVisible());
        QVERIFY(pointAtTitle(*book));
        QTRY_VERIFY(book->joiningLine());
    }

    // There, the page and its source take turns.
    void narrowWindow()
    {
        const auto book = open(u"volcano.html"_s, u"</body>"_s, {900, 600});
        QVERIFY(book);
        // Here is still room for both.
        QTRY_COMPARE(book->page->width(), 493);
        QVERIFY(book->list->isVisible());
        QVERIFY(pointAtTitle(*book));
        QTRY_VERIFY(book->joiningLine());

        book->resize({690, 600});
        QTRY_COMPARE(book->page->width(), 690 - bar);
        QVERIFY(!book->list->isVisible());
        QVERIFY(!book->foldedSource());
        QVERIFY(pointAtTitle(*book));
        const auto side = [&](const QString &name) { return book->itemWith("objectName", name); };
        QVERIFY(side(u"sourceSide"_s));
        QTest::mouseClick(book->window, Qt::LeftButton, {}, centerOf(side(u"sourceSide"_s)));
        QTRY_VERIFY(!book->page->isVisible() && book->list->isVisible());

        // The source does everything it does beside the page.
        const int row = book->rowWith(u"<h2>"_s);
        QVERIFY(book->pointAtRow(row, [&] { return book->styles()->label() == u"h2"_s; }));
        const QPoint place = pressFontSize(*book);
        QVERIFY(!place.isNull());
        drag(*book, place, 10);
        QTest::mouseRelease(book->window, Qt::LeftButton, {}, place + QPoint(10, 0));
        QTRY_VERIFY2(book->rowWith(u"<h2 style=\"font-size: "_s) >= 0,
                     qPrintable(book->sourceTextNow()));

        const QImage before = book->window->grabWindow();
        QTest::mouseClick(book->window, Qt::LeftButton, {}, centerOf(side(u"pageSide"_s)));
        QTRY_VERIFY(book->page->isVisible() && !book->list->isVisible());
        QTRY_VERIFY(book->window->grabWindow() != before);
        QVERIFY(pointAtTitle(*book));

        // With room for both, both are there.
        book->resize({1200, 700});
        QTRY_VERIFY(book->page->isVisible() && book->list->isVisible());
    }

    // The page moves down for a strip, and pointing at it moves along.
    void strips()
    {
        const auto book = open(u"pointing.html"_s, u"Heading"_s);
        QVERIFY(book);
        const double top = book->scenePoint({}).y();
        const double height = book->page->height();
        QQmlComponent component(&book->qml);
        component.setData("import QtQuick\nimport Wakaba.Ui\n"
                          "DownloadStrip { width: parent?.width ?? 0; fileName: 'volcano.pdf' }",
                          {});
        const std::unique_ptr<QObject> strip(component.create());
        QVERIFY2(strip, qPrintable(component.errorString()));
        auto *view = book->itemWith("covered", false);
        QVERIFY(view);
        QQmlListReference(view, "strips").append(strip.get());

        QTRY_COMPARE(book->scenePoint({}).y(), top + 57);
        QCOMPARE(book->page->height(), height - 57);
        QCOMPARE(strip->property("width").toDouble(), book->window->width() - bar);
        QVERIFY(pointAtHeading(*book));
        QTRY_VERIFY(!book->boxOfColor(outlineGreen).isEmpty());
        const QRectF outline = book->boxOfColor(outlineGreen);
        QVERIFY(outline.contains(book->live()->pointedBox()));
        QTRY_VERIFY(book->joiningLine());

        strip->setProperty("visible", false);
        QTRY_COMPARE(book->scenePoint({}).y(), top);
        QCOMPARE(book->page->height(), height);
    }

    void clickedLineIsKept()
    {
        const auto book = open(u"volcano.html"_s, u"</body>"_s);
        QVERIFY(book);
        const int row = book->rowWith(u"<h2>"_s);
        QVERIFY(book->pointAtRow(row, [&] { return book->styles()->label() == u"h2"_s; }));
        QTRY_VERIFY(book->hasRoomForStyles());
        book->showRow(row);
        QTest::mouseClick(book->window, Qt::LeftButton, {}, book->rowPoint(row));
        const int heading = book->live()->pointedNode();
        // Slowly upwards, away from the CSS.
        for (int index = row - 1; index > row - 4; --index) {
            QTest::mouseMove(book->window, book->rowPoint(index));
            QTest::qWait(2 * pointing::settleAfter);
            QCOMPARE(book->live()->pointedNode(), heading);
        }
        QVERIFY(book->pointAtPage({100, 110}, [&] { return book->styles()->label() == u"h1"_s; }));
        QVERIFY(book->pointAtRow(row, [&] { return book->styles()->label() == u"h2"_s; }));
    }

    // Another line is still waiting to count when the kid presses on a number of the title.
    void pressingBeforeALineCounts()
    {
        const auto book = open(u"volcano.html"_s, u"</body>"_s);
        QVERIFY(book);
        for (const int pause : {0, 40}) {
            QVERIFY(pointAtTitle(*book));
            QTRY_VERIFY(book->hasRoomForStyles());
            const int heading = book->live()->pointedNode();
            const QPoint number = book->fontSizePlace().toPoint();
            // The mouse is at home in the source, and not on its way from the page.
            QTest::mouseMove(book->window, book->rowPoint(book->rowWith(u"<h1"_s)));
            QTest::qWait(Book::rest);
            QCOMPARE(book->live()->pointedNode(), heading);

            QTest::mouseMove(book->window, book->rowPoint(book->rowWith(u"<header>"_s)));
            QTest::qWait(pause);
            QTest::mouseMove(book->window, number);
            QTest::mousePress(book->window, Qt::LeftButton, {}, number);
            // If the computer was slow, the line counted before the press.
            const int pressed = book->live()->pointedNode();
            QTest::qWait(2 * pointing::settleAfter);
            QCOMPARE(book->live()->pointedNode(), pressed);
            QTest::mouseRelease(book->window, Qt::LeftButton, {}, number);
            // A click on the number starts to type it.
            QTest::keyClick(book->window, Qt::Key_Escape);
        }
    }

    void mixingAColor()
    {
        const auto book = openPointing();
        QVERIFY(book);
        QVERIFY(pointAtHeading(*book));
        QTRY_VERIFY(book->hasRoomForStyles());
        const int heading = book->live()->pointedNode();
        const QPoint paragraph = book->scenePoint({100, 100}).toPoint();
        // On the heading, beside its text.
        const QPointF plain = book->scenePoint({210, 50});
        QCOMPARE(pixel(*book, plain.x(), plain.y()), QColor(0xff, 0xd0, 0xd0));

        // Whatever moves under the mouse is not what the kid points at.
        QTest::qWait(2 * pointing::settleAfter);
        QCOMPARE(book->live()->pointedNode(), heading);
        QQuickItem *row = book->itemWith("name", u"background-color"_s);
        QVERIFY(row);
        QTest::mouseClick(book->window, Qt::LeftButton, {},
                          centerOf(row->property("swatchButton").value<QQuickItem *>()));
        QQuickItem *red = nullptr;
        QTRY_VERIFY(red = book->itemWith("name", u"Red"_s));
        const auto shown = [&] { return book->colorShown(u"background-color"_s); };
        const auto onPage = [&] { return pixel(*book, plain.x(), plain.y()); };

        QTest::mouseClick(book->window, Qt::LeftButton, {}, centerOf(red));
        QTRY_VERIFY(shown().red() > 80 && shown().red() < 180);
        QCOMPARE(shown().green(), 0xd0);
        QTRY_COMPARE(onPage(), shown());
        QTRY_VERIFY(
                book->pointedText().contains(u"background-color: "_s + shown().name().toUpper()));

        // On the way to the page and back, the element stays.
        for (int step = 0; step < 10; ++step) {
            QTest::mouseMove(book->window, paragraph + QPoint(step, 0));
            QTest::qWait(pointing::settleAfter / 5);
        }
        QCOMPARE(book->live()->pointedNode(), heading);
        QTest::mouseMove(book->window, book->rowPoint(book->rowWith(u"<p>"_s)));
        QTest::qWait(2 * pointing::settleAfter);
        QCOMPARE(book->live()->pointedNode(), heading);

        QTest::keyClick(book->window, Qt::Key_Escape);
        QTRY_VERIFY(!book->itemWith("name", u"Red"_s));
        QVERIFY(book->pointAtPage({100, 100}, [&] { return book->styles()->label() == u"p"_s; }));
        // The color stays, and can be taken back.
        QCOMPARE(onPage().green(), 0xd0);
        QVERIFY(onPage().red() < 180);
        QVERIFY(pointAtHeading(*book));
        QQuickItem *undo = nullptr;
        QTRY_VERIFY(undo = book->undoOf(u"background-color"_s));
        QTest::mouseClick(book->window, Qt::LeftButton, {}, centerOf(undo));
        QTRY_COMPARE(onPage(), QColor(0xff, 0xd0, 0xd0));
    }

    // Unlike the small mixer test this uses the real browser, its page and its
    // popup. Undo is clicked immediately after release, without closing the mixer.
    void colorUndoRightAfterDragging()
    {
        const auto book = openPointing();
        QVERIFY(book);
        QVERIFY(pointAtHeading(*book));
        QTRY_VERIFY(book->hasRoomForStyles());
        QVERIFY(!book->colorShown(u"missing-property"_s).isValid());
        const QPointF plain = book->scenePoint({210, 50});
        const QColor original(0xff, 0xd0, 0xd0);
        QTRY_COMPARE(pixel(*book, plain.x(), plain.y()), original);
        QQuickItem *row = book->itemWith("name", u"background-color"_s);
        QVERIFY(row);
        QTest::mouseClick(book->window, Qt::LeftButton, {},
                          centerOf(row->property("swatchButton").value<QQuickItem *>()));
        QQuickItem *red = nullptr;
        QTRY_VERIFY(red = book->itemWith("name", u"Red"_s));
        QSignalSpy opened(book->window, &QQuickWindow::frameSwapped);
        book->window->update();
        QTRY_VERIFY(!opened.isEmpty());
        QQuickItem *slider = book->itemOfType("QQuickSlider");
        QVERIFY(slider && slider->parentItem() == red);
        QVERIFY(slider->width() > 0 && slider->height() > 0);
        const QPoint start =
                slider->mapToScene({slider->width() - 10, slider->height() / 2}).toPoint();
        const QPoint end =
                slider->mapToScene({slider->width() / 3, slider->height() / 2}).toPoint();
        QSignalSpy moved(red, SIGNAL(moved(QColor)));
        QVERIFY(moved.isValid());
        QTest::mousePress(book->window, Qt::LeftButton, {}, start);
        drag(*book, start, end.x() - start.x());
        QTRY_VERIFY(!moved.isEmpty());
        QTRY_VERIFY(book->colorShown(u"background-color"_s).isValid()
                    && book->colorShown(u"background-color"_s).red() < 150);
        QTRY_COMPARE(pixel(*book, plain.x(), plain.y()), book->colorShown(u"background-color"_s));
        QQuickItem *undo = nullptr;
        QTRY_VERIFY(undo = book->undoOf(u"background-color"_s));
        // The kid can see the button before releasing the slider. No synthetic
        // click at its pre-layout position, and no post-release settling delay.
        QSignalSpy frames(book->window, &QQuickWindow::frameSwapped);
        book->window->update();
        QTRY_VERIFY(!frames.isEmpty());
        undo = book->undoOf(u"background-color"_s);
        QVERIFY(undo);
        QVERIFY(undo->width() > 0 && undo->height() > 0);
        const QPoint undoPlace = centerOf(undo);
        QTest::mouseRelease(book->window, Qt::LeftButton, {}, end);
        QTest::mouseClick(book->window, Qt::LeftButton, {}, undoPlace);
        QTRY_COMPARE(book->colorShown(u"background-color"_s), original);
        QTRY_COMPARE(pixel(*book, plain.x(), plain.y()), original);
        QTRY_VERIFY(!book->undoOf(u"background-color"_s));
    }

    // The mixer covers lines of the source, and when it goes, the mouse is on them.
    void elementStaysAfterMixing()
    {
        const auto book = open(u"volcano.html"_s, u"</body>"_s, {1440, 900});
        QVERIFY(book);
        QVERIFY(pointAtTitle(*book));
        const int heading = book->live()->pointedNode();
        QQuickItem *row = nullptr;
        QTRY_VERIFY(row = book->itemWith("name", u"background-color"_s));
        QTRY_VERIFY(book->hasRoomForStyles());
        QTest::mouseClick(book->window, Qt::LeftButton, {},
                          centerOf(row->property("swatchButton").value<QQuickItem *>()));
        QQuickItem *red = nullptr;
        QTRY_VERIFY(red = book->itemWith("name", u"Red"_s));
        const QPoint place = centerOf(red);
        QTest::mouseMove(book->window, place);
        QTest::mouseClick(book->window, Qt::LeftButton, {}, place);
        // There are lines below it.
        const int lastRow = int(book->source()->rowCount()) - 1;
        QVERIFY(book->rowItem(lastRow));
        QVERIFY(book->rowItem(lastRow)->mapToScene({}).y() > place.y());
        QTRY_VERIFY(book->undoOf(u"background-color"_s));
        QTest::keyClick(book->window, Qt::Key_Escape);
        QTRY_VERIFY(!book->itemWith("name", u"Red"_s));
        for (int step = 0; step < 10; ++step) {
            QTest::mouseMove(book->window, place - QPoint(0, step * 3));
            QTest::qWait(50);
        }
        QTest::qWait(2 * pointing::settleAfter);
        QCOMPARE(book->live()->pointedNode(), heading);
        QVERIFY(book->undoOf(u"background-color"_s));
    }

    void pageThatInsists()
    {
        const auto book = open(u"insisting.html"_s, u"</body>"_s);
        QVERIFY(book);
        QVERIFY(pointAtHeading(*book));
        const QPoint place = pressFontSize(*book);
        QVERIFY(!place.isNull());
        drag(*book, place, 20);
        QTest::mouseRelease(book->window, Qt::LeftButton, {}, place + QPoint(20, 0));
        QTRY_VERIFY(book->itemWith("text", u"This page insists on its own value"_s));
        QCOMPARE(book->styles()->data(book->styles()->index(0), StyleModel::NumberRole).toInt(),
                 30);
        const QQuickItem *number = book->itemWith("label", u"Drag font size"_s);
        QVERIFY(number);
        QCOMPARE(number->property("value").toDouble(), 30.0);
        QVERIFY(std::ranges::any_of(number->childItems(), [](const QQuickItem *child) {
            return child->isVisible() && child->property("text").toString() == u"30"_s;
        }));
    }

    void pageChangesWhileDragging()
    {
        const auto book = open(u"volcano.html"_s, u"</body>"_s);
        QVERIFY(book);
        QVERIFY(book->pointAtPage({100, 110}, [&] { return book->styles()->label() == u"h1"_s; }));
        QTRY_VERIFY(book->hasRoomForStyles());
        const QPoint place = pressFontSize(*book);
        QVERIFY(!place.isNull());
        drag(*book, place, 10);
        QVERIFY(openAddress(book->window, m_server.address(u"strict.html"_s)));
        QTRY_VERIFY_WITH_TIMEOUT(book->rowWith(u"<h1>Strict</h1>"_s) >= 0, 15000);
        QVERIFY(!book->sourceTextNow().contains(u"volcano"_s));
        QCOMPARE(book->styles()->label(), QString());
        QCOMPARE(book->styles()->rowCount(), 0);
        QCOMPARE(book->live()->pointedNode(), 0);
        QCOMPARE(book->live()->pointedBox(), QRectF());
        // The button is still down, but there is nothing to drag any more.
        drag(*book, place + QPoint(10, 0), 30);
        QTest::qWait(500);
        QTest::mouseRelease(book->window, Qt::LeftButton, {}, place + QPoint(40, 0));
        QVERIFY(book->rowWith(u"<h1>Strict</h1>"_s) >= 0);
        QVERIFY(!book->sourceTextNow().contains(u"style="_s));
    }

    void sourceFollowsThePage()
    {
        const auto book = open(u"long.html"_s, u"Part 40"_s);
        QVERIFY(book);
        QTRY_VERIFY(book->live()->isDark());
        const auto offset = [&] { return book->list->property("contentY").toDouble(); };
        // The number of the part whose rows are in the middle of the source.
        const auto partInSource = [&] {
            const double middle = offset() + book->list->height() / 2;
            int row = book->rows->rowAt(middle);
            while (row >= 0 && !book->rowText(row).startsWith(u"<h2>Part "_s))
                --row;
            return row < 0 ? 0 : book->rowText(row).section(u' ', 1).section(u'<', 0, 0).toInt();
        };
        const auto scrollPage = [&](int distance) {
            scroll(*book, book->scenePoint({300, 200}), {}, {0, -distance});
        };
        // Moves the mouse there first: the side touched last leads.
        QVERIFY(book->pointAtPage({300, 200}, [&] { return book->live()->pointedNode() != 0; }));

        int last = 0;
        for (int i = 0; i < 12; ++i) {
            scrollPage(400);
            QTest::qWait(300);
            const int part = partInSource();
            QVERIFY2(part >= last, qPrintable(u"from %1 back to %2"_s.arg(last).arg(part)));
            last = part;
        }
        QVERIFY2(last > 5, qPrintable(QString::number(last)));

        // Both stand still when nobody moves anything.
        const auto pageOffset = [&] { return book->live()->pageScroll().y(); };
        QTRY_COMPARE(pageOffset(), 12 * 400);
        // The source comes to rest a bit later, whenever the computer has time for it.
        double resting = -1;
        QTRY_VERIFY_WITH_TIMEOUT((QTest::qWait(500), std::exchange(resting, offset()) == offset()),
                                 15000);
        const double pageAt = pageOffset();
        const double sourceAt = offset();
        QTest::qWait(1000);
        QCOMPARE(pageOffset(), pageAt);
        QCOMPARE(offset(), sourceAt);

        // Scrolling the source leaves the page where it is.
        const QPointF inSource = book->list->mapToScene({200, 200});
        QTest::mouseMove(book->window, inSource.toPoint());
        QTest::mouseMove(book->window, inSource.toPoint() + QPoint(1, 0));
        for (int i = 0; i < 40 && partInSource() > last / 2; ++i) {
            scroll(*book, inSource, {0, 1200});
            QTest::qWait(300);
        }
        QVERIFY(offset() < sourceAt - 100);
        QTest::qWait(1000);
        QCOMPARE(pageOffset(), pageAt);

        // A click scrolls the page to the element, and the source stays.
        int row = book->rows->rowAt(offset() + 200);
        while (!book->rowText(row).startsWith(u"<h2>"_s))
            ++row;
        const int part = book->rowText(row).section(u' ', 1).section(u'<', 0, 0).toInt();
        QVERIFY2(part < last - 2, qPrintable(u"%1 of %2"_s.arg(part).arg(last)));
        book->showRow(row);
        QTRY_VERIFY(book->rowItem(row));
        const double before = offset();
        QTest::mouseClick(book->window, Qt::LeftButton, {}, book->rowPoint(row));
        QTRY_VERIFY(pageOffset() < pageAt - 100);
        QTRY_COMPARE(book->live()->pointedNode(), book->source()->rows().at(row).element);
        QTRY_VERIFY(QRectF(QPointF(), book->page->size()).contains(book->live()->pointedBox()));
        QTest::qWait(500);
        QCOMPARE(offset(), before);
    }

    void backForwardAndReload()
    {
        const auto book = open(u"volcano.html"_s, u"</body>"_s);
        QVERIFY(book);
        QTRY_VERIFY(!book->page->canGoBack());
        const auto press = [&](const QString &label) {
            QQuickItem *button = book->itemWith("label", label);
            QVERIFY(button);
            QVERIFY(button->isEnabled());
            QTest::mouseClick(book->window, Qt::LeftButton, {},
                              button->mapToScene(button->boundingRect().center()).toPoint());
        };
        QVERIFY(!book->itemWith("label", u"Back"_s)->isEnabled());

        QVERIFY(openAddress(book->window, m_server.address(u"strict.html"_s)));
        QTRY_VERIFY_WITH_TIMEOUT(book->rowWith(u"<h1>Strict</h1>"_s) >= 0, 15000);
        QTRY_VERIFY(book->page->canGoBack());
        press(u"Back"_s);
        QTRY_VERIFY_WITH_TIMEOUT(book->rowWith(u"How volcanoes form"_s) >= 0, 15000);
        QTRY_COMPARE(book->page->title(), u"Volcanoes"_s);
        QVERIFY(book->itemWith("text", m_server.address(u"volcano.html"_s).toString()));
        QTRY_VERIFY(book->page->canGoForward());
        press(u"Forward"_s);
        QTRY_VERIFY_WITH_TIMEOUT(book->rowWith(u"<h1>Strict</h1>"_s) >= 0, 15000);

        QVERIFY(pointAtHeading(*book));
        QSignalSpy reset(book->source(), &SourceModel::modelReset);
        press(u"Reload"_s);
        QTRY_VERIFY(reset.count() >= 2);
        QTRY_VERIFY_WITH_TIMEOUT(book->rowWith(u"<h1>Strict</h1>"_s) >= 0, 15000);
        QVERIFY(pointAtHeading(*book));
    }

    // The page moves, the mouse doesn't: nobody touches anything then.
    void restingMouse()
    {
        const auto book = open(u"animation.html"_s, u"</body>"_s);
        QVERIFY(book);
        QVERIFY(book->pointAtPage({200, 200}, [&] { return book->live()->pointedNode() != 0; }));
        QTest::qWait(500);
        QSignalSpy touched(book->page, &PageView::touched);
        QSignalSpy moving(book->page, &PageView::mouseMoving);
        QSignalSpy pictures(book->window, &QQuickWindow::frameSwapped);
        QTRY_VERIFY(pictures.count() > 20);
        QCOMPARE(touched.count(), 0);
        QCOMPARE(moving.count(), 0);
        QTest::mouseMove(book->window, book->scenePoint({210, 200}).toPoint());
        QTRY_COMPARE(touched.count(), 1);
    }

    void pageThatClosesItself()
    {
        const auto book = open(u"closing.html"_s, u"Goodbye"_s);
        QVERIFY(book);
        QVERIFY(book->pointAtPage({60, 40}, [&] { return book->styles()->label() == u"h1"_s; }));
        QTest::mouseClick(book->window, Qt::LeftButton, {}, book->scenePoint({60, 40}).toPoint());
        QTest::keyClick(book->window, Qt::Key_C);
        // It was the only one in the window, which stays with an empty tab.
        const QPointer<PageView> closed = book->page;
        QTRY_VERIFY(!closed);
        QTRY_VERIFY(book->window->property("view").value<PageView *>());
        QVERIFY(book->window->property("view").value<PageView *>()->isEmpty());
        QVERIFY(book->window->isVisible());
        QVERIFY(open(u"strict.html"_s, u"Strict"_s));
    }

    // A window that is closed in the middle of something takes everything with it.
    void closing_data()
    {
        QTest::addColumn<QString>("moment");
        for (const char *moment : {"loading", "reading", "pointing", "dragging", "scrolling"})
            QTest::newRow(moment) << QString::fromLatin1(moment);
    }
    void closing()
    {
        QFETCH(QString, moment);
        for (int round = 0; round < 3; ++round) {
            std::unique_ptr<Book> book;
            if (moment == u"loading") {
                book = std::make_unique<Book>(m_engine, m_server.address(u"long.html"_s));
                QVERIFY(QTest::qWaitForWindowExposed(book->window));
                QTest::qWait(round * 100);
            } else if (moment == u"reading") {
                book = std::make_unique<Book>(m_engine, m_server.address(u"long.html"_s));
                QTRY_VERIFY_WITH_TIMEOUT(book->source(), 15000);
                QTRY_VERIFY_WITH_TIMEOUT(book->source()->rowCount() > 0, 15000);
            } else {
                book = open(u"volcano.html"_s, u"</body>"_s);
                QVERIFY(book);
            }
            const QPoint title = book->scenePoint({100, 110}).toPoint();
            if (moment == u"pointing") {
                for (int step = 0; step < 5; ++step)
                    QTest::mouseMove(book->window, title + QPoint(0, 20 * step));
            } else if (moment == u"dragging") {
                QVERIFY(book->pointAtPage({100, 110},
                                          [&] { return book->styles()->label() == u"h1"_s; }));
                const QPoint place = pressFontSize(*book);
                QVERIFY(!place.isNull());
                drag(*book, place, 10);
            } else if (moment == u"scrolling") {
                for (int step = 0; step < 5; ++step)
                    scroll(*book, title, {}, {0, -40});
            }
            book.reset();
            // Alloy keeps one empty process ready for the next page.
            QTRY_VERIFY_WITH_TIMEOUT(pageProcesses().size() <= 1, 15000);
        }
        // The next window has nothing in common with the last one, not even that.
        const QList<pid_t> left = pageProcesses();
        QVERIFY(open(u"strict.html"_s, u"Strict"_s));
        const QList<pid_t> now = pageProcesses();
        QVERIFY(!now.isEmpty());
        for (const pid_t process : left)
            QVERIFY(!now.contains(process));
    }

    // Types into the words on the right, and the page on the left has them with each key.
    void typingInTheSource()
    {
        const auto book = openPink(u"editing.html"_s, u"Volcanoes"_s);
        QVERIFY(book);
        const auto heading = [&] { return textInPage(*book, u"h1.textContent"_s); };
        QVERIFY(book->pointAtText(u"Volcanoes"_s, [&] {
            return book->pointedText().contains(u"Volcanoes") && book->hasPageAnswered();
        }));
        // On the first letter, after "<h1>".
        clickInRow(*book, u"Volcanoes"_s, 4);
        QVERIFY(book->source()->isEditing());
        type(*book, u"Hot "_s);
        QCOMPARE(book->pointedText(), u"<h1>Hot Volcanoes</h1>"_s);
        QTRY_COMPARE(heading(), u"Hot Volcanoes"_s);
        QTest::keyClick(book->window, Qt::Key_End);
        type(*book, u"!"_s);
        QTRY_COMPARE(heading(), u"Hot Volcanoes!"_s);

        // The element stays, wherever the mouse goes meanwhile.
        QTest::mouseMove(book->window, book->scenePoint({60, 80}).toPoint());
        QTest::qWait(Book::rest);
        QVERIFY2(book->pointedText().contains(u"Hot Volcanoes!"), qPrintable(book->pointedText()));

        QTest::keyClick(book->window, Qt::Key_Return);
        QVERIFY(!book->source()->isEditing());
        type(*book, u"x"_s);
        QTest::qWait(300);
        QCOMPARE(heading(), u"Hot Volcanoes!"_s);
        QCOMPARE(m_server.said().filter(u"key "_s), QStringList());

        QVERIFY(book->source()->canUndo());
        QTest::mouseClick(book->window, Qt::LeftButton, {},
                          centerOf(book->itemWith("text", u"Undo"_s)));
        QTRY_COMPARE(heading(), u"Volcanoes"_s);
        QTRY_COMPARE(book->rowWith(u"<h1>Volcanoes</h1>"_s) >= 0, true);
        QVERIFY(!book->source()->canUndo());
    }

    // The page changes what somebody typed. While they type they don't notice; afterwards the
    // line says so, and the words can come back.
    void pageChangesWhatWasTyped()
    {
        const auto book = openPink(u"editing.html"_s, u"Volcanoes"_s);
        QVERIFY(book);
        const auto heading = [&] { return textInPage(*book, u"h1.textContent"_s); };
        const auto write = [&](const QString &text) {
            run(book->page, u"document.querySelector('h1').firstChild.data = '%1'"_s.arg(text));
        };
        const auto button = [&] { return book->itemWith("text", u"Put my words back"_s); };
        clickInRow(*book, u"Volcanoes"_s, 4);
        type(*book, u"Hot "_s);
        QTRY_COMPARE(heading(), u"Hot Volcanoes"_s);
        write(u"Mine"_s);
        QTRY_COMPARE(heading(), u"Mine"_s);
        QVERIFY(book->sourceTextNow().contains(u"<h1>Hot Volcanoes</h1>"));
        type(*book, u"red "_s);
        QTRY_COMPARE(heading(), u"Hot red Volcanoes"_s);
        QVERIFY(!button());
        QTest::keyClick(book->window, Qt::Key_Return);

        write(u"Mine"_s);
        QTRY_VERIFY(button());
        QVERIFY(book->sourceTextNow().contains(u"<h1>Mine</h1>"));
        // It gets its place when it is drawn.
        book->window->grabWindow();
        QTest::mouseClick(book->window, Qt::LeftButton, {}, centerOf(button()));
        QTRY_COMPARE(heading(), u"Hot red Volcanoes"_s);
        QTRY_VERIFY(!button());
        QVERIFY(book->sourceTextNow().contains(u"<h1>Hot red Volcanoes</h1>"));
        QCOMPARE(m_server.said().filter(u"key "_s), QStringList());
    }

    // Types a size, a color and a new line under the source.
    void typingStyles()
    {
        const auto book = openPink(u"editing.html"_s, u"Volcanoes"_s);
        QVERIFY(book);
        const auto computed = [&](const QString &property) {
            return textInPage(*book, u"h1.computedStyleMap().get('%1').toString()"_s.arg(property));
        };
        QVERIFY(book->pointAtText(u"Volcanoes"_s, [&] {
            return book->pointedText().contains(u"Volcanoes") && book->hasPageAnswered();
        }));
        QTRY_VERIFY(book->hasRoomForStyles());
        QTRY_VERIFY(book->itemWith("label", u"Drag font size"_s));
        const auto click = [&](const QQuickItem *item) {
            const QPoint place = centerOf(item);
            QTest::mouseMove(book->window, place);
            QTest::mouseClick(book->window, Qt::LeftButton, {}, place);
        };
        const auto selectAll = [&] {
            QTest::keyClick(book->window, Qt::Key_A, Qt::ControlModifier);
        };
        click(book->itemWith("label", u"Drag font size"_s));
        selectAll();
        type(*book, u"64"_s);
        QTRY_COMPARE(computed(u"font-size"_s), u"64px"_s);
        QTest::keyClick(book->window, Qt::Key_Return);

        QTRY_VERIFY(book->itemWith("label", u"Change color"_s));
        click(book->itemWith("label", u"Change color"_s));
        selectAll();
        type(*book, u"red"_s);
        QTRY_COMPARE(computed(u"color"_s), u"rgb(255, 0, 0)"_s);
        type(*book, u"d"_s);
        QTRY_VERIFY(book->itemWith("text", u"That is not a color"_s));
        QTest::keyClick(book->window, Qt::Key_Backspace);
        QTRY_VERIFY(!book->itemWith("text", u"That is not a color"_s));
        QTest::keyClick(book->window, Qt::Key_Return);
        // The page's own words for it.
        QTRY_VERIFY(book->itemWith("text", u"#FF0000"_s));

        click(book->itemWith("text", u"+ Add a line"_s));
        type(*book, u"font-stile: italic"_s);
        QTRY_VERIFY(book->itemWith("text", u"CSS has no font-stile"_s));
        selectAll();
        type(*book, u"font-style: italic"_s);
        QTRY_COMPARE(computed(u"font-style"_s), u"italic"_s);
        QTest::keyClick(book->window, Qt::Key_Return);
        QTRY_VERIFY(book->itemWith("name", u"font-style"_s));
        // A color that has become red slowly would insist by now.
        QTest::qWait(1500);
        QVERIFY(!book->itemWith("text", u"This page insists on its own value"_s));
        QCOMPARE(m_server.said().filter(u"key "_s), QStringList());

        for (const auto &[property, value] :
             {std::pair(u"font-style"_s, u"normal"_s), std::pair(u"color"_s, u"rgb(38, 54, 83)"_s),
              std::pair(u"font-size"_s, u"32px"_s)}) {
            book->source()->undo();
            QTRY_COMPARE(computed(property), value);
        }
        QVERIFY(!book->source()->canUndo());
        QTRY_COMPARE(textInPage(*book, u"h1.outerHTML"_s), u"<h1>Volcanoes</h1>"_s);
    }

    // While an address makes no sense, the page keeps the last one that did, and the line says so.
    void typingAWrongAddress()
    {
        const auto book = openPink(u"editing.html"_s, u"Volcanoes"_s);
        QVERIFY(book);
        const auto address = [&] { return textInPage(*book, u"a.getAttribute('href')"_s); };
        const auto remark = [&] {
            const QQuickItem *note = book->itemWith("objectName", u"remark"_s);
            return note ? note->parentItem()->property("remark").toString() : QString();
        };
        clickInRow(*book, u"<a href"_s, 9);
        QTest::keyClick(book->window, Qt::Key_A, Qt::ControlModifier);
        type(*book, u"https:"_s);
        QTRY_COMPARE(remark(), u"Add a site after https://. Your old link still works."_s);
        type(*book, u"//"_s);
        QTRY_COMPARE(remark(), u"Add a site after https://. Your old link still works."_s);
        // "https" on its own was an address, too.
        QTRY_COMPARE(address(), u"/volcano.html"_s);
        type(*book, u"lava.example"_s);
        QTRY_COMPARE(address(), u"https://lava.example"_s);
        QCOMPARE(remark(), QString());
        type(*book, u":x"_s);
        QTRY_COMPARE(remark(), u"This address doesn't work. Your old link still works."_s);
        QTest::keyClick(book->window, Qt::Key_Return);
        QVERIFY(book->rowWith(u"https://lava.example:x"_s) >= 0);
        QTRY_COMPARE(address(), u"/volcano.html"_s);
        QTest::mouseClick(book->window, Qt::LeftButton, {},
                          centerOf(book->itemWith("text", u"Undo"_s)));
        QTRY_COMPARE(address(), u"/volcano.html"_s);
        QTRY_COMPARE(remark(), QString());
    }

    // A text beside others, an attribute, and all of a text deleted and written anew.
    void typingInOtherPlaces()
    {
        const auto book = openPink(u"editing.html"_s, u"Volcanoes"_s);
        QVERIFY(book);
        clickInRow(*book, u"Lava is"_s, 0);
        type(*book, u"Hot "_s);
        QTRY_COMPARE(textInPage(*book, u"p.innerHTML"_s), u"Hot Lava is <b>very</b> hot."_s);
        // A click on something else is the end of it, and starts there.
        clickInRow(*book, u"<a href"_s, 9);
        QTest::keyClick(book->window, Qt::Key_End);
        type(*book, u"#top"_s);
        QTRY_COMPARE(textInPage(*book, u"a.getAttribute('href')"_s), u"/volcano.html#top"_s);
        QTest::keyClick(book->window, Qt::Key_Escape);
        QTRY_COMPARE(textInPage(*book, u"a.getAttribute('href')"_s), u"/volcano.html"_s);

        clickInRow(*book, u"Volcanoes"_s, 4);
        QTest::keyClick(book->window, Qt::Key_A, Qt::ControlModifier);
        QTest::keyClick(book->window, Qt::Key_Delete);
        QTRY_COMPARE(textInPage(*book, u"h1.innerHTML"_s), QString());
        type(*book, u"Etna"_s);
        QTRY_COMPARE(textInPage(*book, u"h1.innerHTML"_s), u"Etna"_s);
        QCOMPARE(m_server.said().filter(u"key "_s), QStringList());

        // Reloading brings back the page.
        QTest::keyClick(book->window, Qt::Key_F5);
        QTRY_VERIFY_WITH_TIMEOUT(book->rowWith(u"<h1>Volcanoes</h1>"_s) >= 0, 15000);
        QVERIFY(!book->source()->canUndo());
    }

    void typingAnAddress()
    {
        const Book book(m_engine, QUrl());
        QVERIFY(QTest::qWaitForWindowActive(book.window));
        const auto text = [&] { return book.addressField()->property("text").toString(); };
        const auto enter = [&](const QString &address) {
            QTest::mouseClick(book.window, Qt::LeftButton, {}, centerOf(book.addressField()));
            QTest::keySequence(book.window, QKeySequence::SelectAll);
            for (const QChar letter : address)
                QTest::keyClick(book.window, letter.toLatin1());
            QTest::keyClick(book.window, Qt::Key_Return);
        };
        const auto isNotAnAddress = [&] {
            return book.sourceTextNow().contains(u"<h1>That is not an address</h1>"_s);
        };
        QVERIFY(book.itemWith("text", u"No page yet"_s));

        // What was typed stays for correcting, and stays here.
        const QString question = u"how do volcanoes work"_s;
        enter(question);
        QTRY_VERIFY_WITH_TIMEOUT(isNotAnAddress(), 15000);
        QVERIFY(book.page->isOwnPage());
        QCOMPARE(book.page->shownAddress(), QString());
        QCOMPARE(text(), question);
        QVERIFY(book.addressField()->hasActiveFocus());
        QVERIFY(!book.itemWith("text", u"No page yet"_s));

        const QString address = m_server.address(u"strict.html"_s).toString();
        enter(address.sliced(QStringView(u"http://").size()));
        QTRY_VERIFY_WITH_TIMEOUT(book.rowWith(u"<h1>Strict</h1>"_s) >= 0, 15000);
        QTRY_COMPARE(text(), address);
        QVERIFY(!book.page->isOwnPage());
        QVERIFY(book.page->hasActiveFocus());

        // Neither the engine's own pages nor files are for typing.
        for (const QString &other : {u"chrome://version"_s, u"file:///etc/passwd"_s}) {
            enter(other);
            QTRY_VERIFY_WITH_TIMEOUT(isNotAnAddress(), 15000);
            QCOMPARE(text(), other);
            book.page->goBack();
            QTRY_VERIFY_WITH_TIMEOUT(book.rowWith(u"<h1>Strict</h1>"_s) >= 0, 15000);
            QTRY_COMPARE(text(), address);
            QVERIFY(!book.page->isOwnPage());
        }

        book.page->goBack();
        QTRY_VERIFY_WITH_TIMEOUT(isNotAnAddress(), 15000);
        QVERIFY(book.page->isOwnPage());
        QTRY_VERIFY(!book.page->canGoBack());
        QCOMPARE(m_server.requests().count(u"/strict.html "_s) > 0, true);
    }

    void siteThatCannotBeShown_data()
    {
        QTest::addColumn<QString>("problem");
        QTest::addColumn<QString>("heading");

        QTest::newRow("no such place") << u"name"_s << u"<h1>No such place</h1>"_s;
        QTest::newRow("no answer") << u"answer"_s << u"<h1>No answer</h1>"_s;
        QTest::newRow("bad certificate")
                << u"certificate"_s << u"<h1>This may not be the real site</h1>"_s;
    }
    void siteThatCannotBeShown()
    {
        QFETCH(QString, problem);
        QFETCH(QString, heading);
        std::unique_ptr<QSslServer> untrusted;
        QUrl address(u"https://no-such-place.invalid/a"_s);
        if (problem == u"answer") {
            PageServer server;
            address = server.address(u"a"_s);
        } else if (problem == u"certificate") {
            untrusted = untrustedServer();
            address = QUrl(u"https://127.0.0.1:%1/a"_s.arg(untrusted->serverPort()));
        }

        // Wide enough for the heading of the source to say all it has to.
        const auto book = open(u"volcano.html"_s, u"</body>"_s, {1300, 700});
        QVERIFY(book);
        // The engine has a message of its own, which should not be seen, not even shortly.
        bool sawEngine = false;
        const auto look = [&] { sawEngine |= book->sourceTextNow().contains(u"ERR_"_s); };
        connect(book->source(), &QAbstractItemModel::modelReset, book->window, look);
        connect(book->source(), &QAbstractItemModel::rowsInserted, book->window, look);

        book->page->open(address);
        QTRY_VERIFY2_WITH_TIMEOUT(book->sourceTextNow().contains(heading),
                                  qPrintable(book->sourceTextNow()), 15000);
        QVERIFY(book->page->isOwnPage());
        QCOMPARE(book->page->shownAddress(), address.toString());
        QVERIFY(book->itemWith("kind", u"HTML / Wakaba"_s));
        QVERIFY(!sawEngine);

        // A page like any other, to point at and to change.
        const int row = book->rowWith(heading);
        QVERIFY(book->pointAtRow(row, [&] { return book->styles()->label() == u"h1"_s; }));
        QTRY_VERIFY(!book->boxOfColor(outlineGreen).isEmpty());
        book->styles()->setNumber(0, 60);
        QTRY_VERIFY(book->rowWith(u"<h1 style=\"font-size: 60px"_s) >= 0);

        book->page->goBack();
        QTRY_VERIFY_WITH_TIMEOUT(book->rowWith(u"How volcanoes form"_s) >= 0, 15000);
        QVERIFY(!book->page->isOwnPage());
        QVERIFY(book->itemWith("kind", u"HTML"_s));
        QTRY_VERIFY(!book->page->canGoBack() && book->page->canGoForward());
        book->page->goForward();
        QTRY_VERIFY_WITH_TIMEOUT(book->sourceTextNow().contains(heading), 15000);
        QVERIFY(book->page->isOwnPage());
        QTRY_VERIFY(book->page->canGoBack());
    }

    // The engine's message stays where Wakaba has no page, and has a source as well.
    void otherProblems()
    {
        const auto book = open(u"volcano.html"_s, u"</body>"_s);
        QVERIFY(book);
        book->page->open(m_server.address(u"circle"_s));
        QTRY_VERIFY2_WITH_TIMEOUT(book->sourceTextNow().contains(u"ERR_TOO_MANY_REDIRECTS"_s),
                                  qPrintable(book->sourceTextNow()), 15000);
        QVERIFY(!book->page->isOwnPage());
        QCOMPARE(QUrl(book->page->shownAddress()).path(), u"/circle"_s);
        book->page->goBack();
        QTRY_VERIFY_WITH_TIMEOUT(book->rowWith(u"How volcanoes form"_s) >= 0, 15000);
    }

    // The engine refuses these without asking anybody.
    void portOfSomethingElse()
    {
        const auto book = open(u"volcano.html"_s, u"</body>"_s);
        QVERIFY(book);
        const QUrl address(u"http://localhost:6000/a"_s);
        book->page->open(address);
        QTRY_VERIFY_WITH_TIMEOUT(book->sourceTextNow().contains(u"<h1>No answer</h1>"_s), 15000);
        QVERIFY(book->page->isOwnPage());
        QCOMPARE(book->page->shownAddress(), address.toString());
        QTRY_VERIFY(book->page->canGoBack());
        book->page->goBack();
        QTRY_VERIFY_WITH_TIMEOUT(book->rowWith(u"How volcanoes form"_s) >= 0, 15000);
    }

    // The first page of a window comes another way than all later ones.
    void startWithASiteThatCannotBeShown()
    {
        const QUrl address(u"https://no-such-place.invalid/"_s);
        const Book book(m_engine, address);
        QTRY_VERIFY_WITH_TIMEOUT(book.sourceTextNow().contains(u"<h1>No such place</h1>"_s), 15000);
        QVERIFY(book.page->isOwnPage());
        QCOMPARE(book.page->shownAddress(), address.toString());
        QTRY_VERIFY(!book.page->isLoading());
        QVERIFY(!book.page->canGoBack());
    }

    void tryingAgain()
    {
        const auto book = open(u"volcano.html"_s, u"</body>"_s);
        QVERIFY(book);
        PageServer late;
        const quint16 port = late.serverPort();
        // With a place in the page, which must not keep the link from asking the site.
        const QUrl address = late.address(u"strict.html#there"_s);
        late.close();
        book->page->open(address);
        QTRY_VERIFY_WITH_TIMEOUT(book->sourceTextNow().contains(u"<h1>No answer</h1>"_s), 15000);

        // Still none. Told for each page that arrives, also for the same address.
        QTRY_VERIFY(!book->page->isLoading());
        QSignalSpy arrived(book->page, &PageView::shownAddressChanged);
        clickOnPage(*book, u">Try again</a>"_s);
        QTRY_VERIFY_WITH_TIMEOUT(!arrived.isEmpty() && !book->page->isLoading(), 15000);
        QTRY_VERIFY(book->sourceTextNow().contains(u"<h1>No answer</h1>"_s));
        QVERIFY(book->page->isOwnPage());

        QVERIFY(late.listen(QHostAddress::LocalHost, port));
        clickOnPage(*book, u">Try again</a>"_s);
        QTRY_VERIFY_WITH_TIMEOUT(book->rowWith(u"<h1>Strict</h1>"_s) >= 0, 15000);
        QVERIFY(!book->page->isOwnPage());
        QCOMPARE(book->page->shownAddress(), address.toString());
        QTRY_VERIFY(!book->page->isLoading());
        // All of that was one step.
        book->page->goBack();
        QTRY_VERIFY_WITH_TIMEOUT(book->rowWith(u"How volcanoes form"_s) >= 0, 15000);
        QTRY_VERIFY(!book->page->canGoBack());
    }

    // Reloading it would send the form again.
    void stoppedAnswerToAForm()
    {
        const auto book = openPink(u"form.html"_s, u"Send"_s);
        QVERIFY(book);
        clickOnPage(*book, u"<button>"_s);
        QTRY_VERIFY_WITH_TIMEOUT(book->rowWith(u"How volcanoes form"_s) >= 0, 15000);
        const auto timesSent = [&] {
            return m_server.requests().filter(u"/volcano.html"_s).size();
        };
        QCOMPARE(timesSent(), 1);
        for (const pid_t process : pageProcesses())
            kill(process, SIGKILL);
        QTRY_VERIFY(book->sourceTextNow().contains(u"<h1>This page stopped working</h1>"_s));
        QCOMPARE(timesSent(), 1);
    }

    void stoppedPage()
    {
        // With a place in the page, which must not make a jump of the way back to it.
        const auto book = open(u"volcano.html#there"_s, u"</body>"_s);
        QVERIFY(book);
        QVERIFY(book->pointAtPage({100, 110}, [&] { return book->styles()->label() == u"h1"_s; }));
        QTRY_VERIFY(book->hasRoomForStyles());
        for (const pid_t process : pageProcesses())
            kill(process, SIGKILL);
        QTRY_VERIFY(book->sourceTextNow().contains(u"<h1>This page stopped working</h1>"_s));
        QVERIFY(book->page->isOwnPage());
        QCOMPARE(book->page->shownAddress(), m_server.address(u"volcano.html#there"_s).toString());
        QCOMPARE(book->live()->pointedNode(), 0);
        QCOMPARE(book->live()->pointedBox(), QRectF());
        QCOMPARE(book->styles()->label(), QString());
        QCOMPARE(book->styles()->rowCount(), 0);
        QTRY_VERIFY(!book->itemWith("label", u"Drag font size"_s));
        QVERIFY(!book->joiningLine());
        clickOnPage(*book, u">Reload</a>"_s);
        QTRY_VERIFY_WITH_TIMEOUT(book->rowWith(u"How volcanoes form"_s) >= 0, 15000);
        QVERIFY(!book->page->isOwnPage());
        QTRY_VERIFY(!book->page->isLoading());
        QVERIFY(!book->page->canGoBack());
        QVERIFY(book->pointAtPage({100, 110}, [&] { return book->styles()->label() == u"h1"_s; }));
        QTRY_VERIFY(book->hasRoomForStyles());

        // When that page stops as well, there is only the window left to say so.
        for (int stopped = 0; stopped < 2; ++stopped) {
            for (const pid_t process : pageProcesses())
                kill(process, SIGKILL);
            if (stopped == 0)
                QTRY_VERIFY(book->sourceTextNow().contains(u"This page stopped working"_s));
        }
        QTRY_VERIFY(book->itemWith("text", u"This page stopped working"_s));
        QTRY_COMPARE(book->source()->rowCount(), 0);
        QVERIFY(!book->page->isOwnPage());

        QQuickItem *button = book->itemWith("objectName", u"reloadStoppedPage"_s);
        QVERIFY(button);
        QTest::mouseClick(book->window, Qt::LeftButton, {},
                          button->mapToScene(button->boundingRect().center()).toPoint());
        QTRY_VERIFY_WITH_TIMEOUT(book->rowWith(u"How volcanoes form"_s) >= 0, 15000);
        QVERIFY(book->pointAtPage({100, 110}, [&] { return book->styles()->label() == u"h1"_s; }));
    }
};

WAKABA_BROWSER_TEST_MAIN(TestOpenBook)
#include "tst_openbook.moc"
