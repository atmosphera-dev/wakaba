// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "clipboardfortests.h"
#include "windowfortests.h"

#include <QClipboard>
#include <QMimeData>
#include <QStandardPaths>

#include <algorithm>

using namespace wakaba;
using namespace Qt::StringLiterals;

// Copies and pastes where Qt and the engine use the clipboard of the same X server.
// Each content is read once and not again: when Qt waits for an engine that can't
// answer meanwhile, it gets nothing, however long that takes.
class TestSharedClipboard : public QObject
{
    Q_OBJECT

public:
    explicit TestSharedClipboard(Engine &engine) : m_engine(engine) { }

private:
    Engine &m_engine;
    PageServer m_server;
    std::unique_ptr<Window> m_window;
    // A text field of the program, not of a page. Looks at the clipboard whenever that
    // changes, to know whether it can paste.
    std::unique_ptr<QQuickItem> m_field;

    static QClipboard *clipboard() { return QGuiApplication::clipboard(); }

    bool said(const QString &text)
    {
        return QTest::qWaitFor([&] { return m_server.said().contains(text); }, patience);
    }
    // A place in the page.
    void click(int x, int y)
    {
        QTest::mouseClick(m_window->window, Qt::LeftButton, {}, m_window->place(x, y));
    }
    void press(int key, quint32 scanCode, const QString &text)
    {
        sendKey(*m_window, key, scanCode, text, Qt::ControlModifier);
    }
    // Scripts and keys take different ways to the page.
    bool prepare(const QString &script)
    {
        m_server.clear();
        run(m_window->view, script + u"; say('prepared')"_s);
        return said(u"prepared"_s);
    }
    bool select(const QString &id)
    {
        m_window->view->forceActiveFocus();
        return prepare(
                u"getSelection().selectAllChildren(document.getElementById('%1'))"_s.arg(id));
    }

    // Does what copies, and waits until Qt hears of it.
    bool copies(const std::function<bool()> &copy)
    {
        clipboard()->setText(u"nothing"_s);
        // The page's next copy comes later than this one, also for the X server.
        QTest::qWait(100);
        QSignalSpy changed(clipboard(), &QClipboard::dataChanged);
        return copy() && QTest::qWaitFor([&] { return !changed.isEmpty(); }, patience);
    }

    // What a paste into the page brings, by kind. Not into the text field, which only
    // takes text.
    QStringList paste()
    {
        m_server.clear();
        click(450, 400);
        press(Qt::Key_V, 55, u"\x16"_s);
        return said(u"pasted all"_s) ? m_server.said() : QStringList{u"no paste"_s};
    }

private slots:
    void initTestCase()
    {
        if (QGuiApplication::platformName() != u"xcb")
            QSKIP("Needs an X server as the desktop");
        if (QStandardPaths::findExecutable(u"xclip"_s).isEmpty())
            QSKIP("Needs xclip");
        m_window = std::make_unique<Window>(m_engine, m_server.address(u"clipboard.html"_s));
        // Without a window manager nobody else does.
        m_window->window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(m_window->window));
        QVERIFY(said(u"ready"_s));
        // Clicks are lost before the page is on screen.
        QTRY_COMPARE_WITH_TIMEOUT(
                m_window->window->grabWindow().pixelColor(m_window->place(450, 400)),
                QColor(Qt::yellow), patience);

        QQmlComponent component(&m_window->qml);
        component.setData("import QtQuick\nTextInput { width: 100; height: 20 }", {});
        m_field.reset(qobject_cast<QQuickItem *>(component.create()));
        QVERIFY(m_field);
        m_field->setParentItem(m_window->window->contentItem());
    }

    void cleanupTestCase()
    {
        m_field.reset();
        m_window.reset();
    }

    void copyFromPage_data()
    {
        QTest::addColumn<std::function<bool()>>("copy");
        QTest::addColumn<QByteArray>("text");
        QTest::addColumn<QByteArray>("html");
        QTest::addColumn<bool>("picture");

        const auto row = [](const char *name, const std::function<bool()> &copy,
                            const QByteArray &text, const QByteArray &html = {},
                            bool picture = false) {
            QTest::newRow(name) << copy << text << html << picture;
        };
        const auto button = [this](int y, const QString &id) {
            return [=, this] {
                m_server.clear();
                click(60, y);
                return said(id + u" copied"_s);
            };
        };
        row(
                "keys, text",
                [this] {
                    m_window->view->forceActiveFocus();
                    if (!prepare(u"document.getElementById('text').value = 'лава';"
                                 "document.getElementById('text').focus();"
                                 "document.getElementById('text').select()"_s))
                        return false;
                    press(Qt::Key_C, 54, u"\x03"_s);
                    return true;
                },
                "лава");
        row(
                "keys, HTML",
                [this] {
                    if (!select(u"mixed"_s))
                        return false;
                    press(Qt::Key_C, 54, u"\x03"_s);
                    return true;
                },
                "molten", ">ten</b>");
        row(
                "menu, text and HTML",
                [this] {
                    return select(u"mixed"_s) && m_window->openMenu(40, 270)
                            && m_window->choose(u"Copy"_s);
                },
                "molten", ">ten</b>");
        row(
                "menu, picture",
                [this] {
                    return m_window->openMenu(40, 330) && m_window->choose(u"Copy picture"_s);
                },
                {}, {}, true);
        row("button, text", button(100, u"button"_s), "Вулкан 1");
        row("button, all kinds", button(160, u"rich"_s), "volcano", "<b>volcano</b>", true);
        row("button, 5 MB", button(220, u"large"_s), QByteArray("Огонь ").repeated(480000));
    }

    void copyFromPage()
    {
        QFETCH(std::function<bool()>, copy);
        QFETCH(QByteArray, text);
        QFETCH(QByteArray, html);
        QFETCH(bool, picture);

        QVERIFY(copies(copy));
        // The field already looked.
        QCOMPARE(m_field->property("canPaste").toBool(), !text.isEmpty());
        QVERIFY(clipboard()->text().toUtf8() == text);
        if (!html.isEmpty())
            QVERIFY(clipboard()->mimeData()->html().contains(QString::fromUtf8(html)));
        if (picture)
            QCOMPARE(QImage::fromData(clipboard()->mimeData()->data(u"image/png"_s)).size(),
                     QSize(60, 40));
        if (!text.isEmpty()) {
            m_field->setProperty("text", QString());
            QVERIFY(QMetaObject::invokeMethod(m_field.get(), "paste"));
            // It holds only so much.
            QVERIFY(m_field->property("text").toString()
                    == QString::fromUtf8(text).left(m_field->property("maximumLength").toInt()));
            QVERIFY(x11.paste(plainText(x11)) == text);
        }
        if (!html.isEmpty())
            QVERIFY(x11.paste(u"text/html"_s).contains(html));
        if (picture) {
            const QImage image = QImage::fromData(x11.paste(u"image/png"_s), "PNG");
            QCOMPARE(image.size(), QSize(60, 40));
        }
    }

    void pasteIntoPage_data()
    {
        QTest::addColumn<bool>("fromProgram");
        QTest::addColumn<QString>("type");
        QTest::addColumn<QByteArray>("data");

        for (const bool fromProgram : {false, true}) {
            const auto row = [=](const char *what) -> QTestData & {
                return QTest::addRow("%s, %s", fromProgram ? "other program" : "Qt", what)
                        << fromProgram;
            };
            row("text") << u"text/plain"_s << QByteArray("Вулкан");
            row("5 MB") << u"text/plain"_s << QByteArray("Пепел ").repeated(480000);
            row("HTML") << u"text/html"_s << QByteArray("<i>пепел</i>");
            row("picture") << u"image/png"_s << picture(Qt::blue);
        }
    }

    void pasteIntoPage()
    {
        QFETCH(bool, fromProgram);
        QFETCH(QString, type);
        QFETCH(QByteArray, data);
        if (fromProgram) {
            QVERIFY(x11.copy(type == u"text/plain" ? plainText(x11) : type, data));
        } else {
            auto *content = new QMimeData;
            content->setData(type, data);
            clipboard()->setMimeData(content);
        }
        // The engine writes pictures anew.
        const QString expected = type == u"image/png" ? u"pasted image/png"_s : pasted(type, data);
        const QStringList all = paste();
        QVERIFY2(std::ranges::any_of(all,
                                     [&](const QString &one) { return one.startsWith(expected); }),
                 qPrintable(all.join(u' ').left(500)));
    }

    // From one place of the page to another, with Qt looking at it between.
    void pageToPage()
    {
        QVERIFY(copies([this] {
            m_server.clear();
            click(60, 160);
            return said(u"rich copied"_s);
        }));
        QCOMPARE(clipboard()->text(), u"volcano"_s);
        const QStringList all = paste();
        QVERIFY(all.contains(pasted(u"text/plain"_s, "volcano")));
        QVERIFY(std::ranges::any_of(
                all, [](const QString &one) { return one.startsWith(u"pasted image/png"); }));
    }
};

WAKABA_BROWSER_TEST_MAIN(TestSharedClipboard)
#include "tst_sharedclipboard.moc"
