// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "passwordinput.h"

#include <QAccessible>
#include <QClipboard>
#include <QGuiApplication>
#include <QImage>
#include <QInputMethodEvent>
#include <QMetaProperty>
#include <QPainter>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

const QString Secret = u"tr0ub4dor"_s;

QList<QAccessible::Event> accessibleEvents;
QStringList accessibleTexts;

// Keeps every text that an assistive program would be told.
void noteUpdate(QAccessibleEvent *event)
{
    accessibleEvents << event->type();
    if (event->type() == QAccessible::TextUpdated) {
        auto *update = static_cast<QAccessibleTextUpdateEvent *>(event);
        accessibleTexts << update->textRemoved() << update->textInserted();
    } else if (event->type() == QAccessible::TextInserted) {
        accessibleTexts << static_cast<QAccessibleTextInsertEvent *>(event)->textInserted();
    } else if (event->type() == QAccessible::TextRemoved) {
        accessibleTexts << static_cast<QAccessibleTextRemoveEvent *>(event)->textRemoved();
    }
}

} // namespace

class TestPasswordInput : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();
    void submits();
    void submitsOnce();
    void submitsPair();
    void givesTheOnlyCopy();
    void takesBackWhatNobodyTook();
    void mayBeDeletedWhileSubmitting();
    void compares();
    void tellsOfEdits();
    void edits();
    void pastesButNeverCopies();
    void takesTextFromInputMethods();
    void replacesTextFromInputMethods_data();
    void replacesTextFromInputMethods();
    void isNotReadableFromOutside_data();
    void isNotReadableFromOutside();
    void hasNoUndo();
    void isWipedWhenHidden();
    void ignoresTypingWhenReadOnly();
    void showsDotsOrText();
    void keepsTheCursorVisible();

private:
    void type(const QString &text);
    // What submitting gives now.
    QString content();
    QImage picture();

    QQmlEngine m_engine;
    std::unique_ptr<QQuickWindow> m_window;
    PasswordInput *m_input = nullptr;
};

void TestPasswordInput::init()
{
    m_window = std::make_unique<QQuickWindow>();
    m_window->resize(300, 40);
    QQmlComponent component(&m_engine);
    component.setData(R"(
        import QtQuick
        import Wakaba.Ui
        PasswordInput {
            width: 200; height: 30
            Accessible.role: Accessible.EditableText
            Accessible.passwordEdit: true
            Accessible.description: "Password"
        })",
                      {});
    m_input = qobject_cast<PasswordInput *>(component.create());
    QVERIFY2(m_input, qPrintable(component.errorString()));
    m_input->setParentItem(m_window->contentItem());
    m_input->setParent(m_window->contentItem());
    m_window->show();
    m_window->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(m_window.get()));
    m_input->forceActiveFocus();
    QVERIFY(m_input->hasActiveFocus());
    accessibleEvents.clear();
    accessibleTexts.clear();
    QAccessible::installUpdateHandler(noteUpdate);
    QAccessible::setActive(true);
}

void TestPasswordInput::cleanup()
{
    QAccessible::installUpdateHandler(nullptr);
    m_window.reset();
}

void TestPasswordInput::type(const QString &text)
{
    for (const QChar letter : text)
        QTest::keyClick(m_window.get(), letter.toLatin1());
}

QString TestPasswordInput::content()
{
    QString taken;
    const auto connection =
            connect(m_input, &PasswordInput::submitted, this, [&](PasswordHandover *password) {
                taken = password->take().text().toString();
            });
    m_input->submit();
    disconnect(connection);
    return taken;
}

QImage TestPasswordInput::picture()
{
    QImage image(200, 30, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QPainter painter(&image);
    m_input->paint(&painter);
    return image;
}

void TestPasswordInput::submitsPair()
{
    PasswordInput next;
    PasswordHandover *first = nullptr;
    PasswordHandover *second = nullptr;
    int calls = 0;
    connect(m_input, &PasswordInput::pairSubmitted, this,
            [&](PasswordHandover *current, PasswordHandover *replacement) {
                first = current;
                second = replacement;
                QVERIFY(m_input->isEmpty());
                QVERIFY(next.isEmpty());
                if (++calls == 1) {
                    QVERIFY(current->take().text() == u"before");
                    QVERIFY(replacement->take().text() == u"after");
                    QVERIFY(current->take().isEmpty());
                    QVERIFY(replacement->take().isEmpty());
                }
            });
    for (int i = 0; i < 2; ++i) {
        type(u"before"_s);
        m_input->submitWith(&next);
        QVERIFY(!m_input->isEmpty());
        QInputMethodEvent event;
        event.setCommitString(u"after"_s);
        QCoreApplication::sendEvent(&next, &event);
        m_input->submitWith(&next);
        QCOMPARE(calls, i + 1);
        QVERIFY(first->take().isEmpty());
        QVERIFY(second->take().isEmpty());
    }
}

void TestPasswordInput::submits()
{
    QSignalSpy sent(m_input, &PasswordInput::submitted);
    QTest::keyClick(m_window.get(), Qt::Key_Return);
    QCOMPARE(sent.count(), 0);
    type(Secret);
    QTest::keyClick(m_window.get(), Qt::Key_Return);
    QCOMPARE(sent.count(), 1);
    type(Secret);
    QCOMPARE(content(), Secret);
}

void TestPasswordInput::givesTheOnlyCopy()
{
    type(Secret);
    Password first;
    Password second;
    connect(m_input, &PasswordInput::submitted, this, [&](PasswordHandover *password) {
        first = password->take();
        second = password->take();
    });
    m_input->submit();
    QCOMPARE(first.text(), Secret);
    QVERIFY(second.isEmpty());
}

void TestPasswordInput::takesBackWhatNobodyTook()
{
    type(Secret);
    PasswordHandover *handover = nullptr;
    connect(m_input, &PasswordInput::submitted, this, [&](PasswordHandover *password) {
        handover = password;
        // QML gets this object, but no way to the text in it.
        const QMetaObject *meta = password->metaObject();
        QCOMPARE(meta->propertyCount(), QObject::staticMetaObject.propertyCount());
        QCOMPARE(meta->methodCount(), QObject::staticMetaObject.methodCount());
    });
    m_input->submit();
    QVERIFY(handover);
    QVERIFY(handover->take().isEmpty());
}

void TestPasswordInput::mayBeDeletedWhileSubmitting()
{
    type(Secret);
    connect(m_input, &PasswordInput::submitted, this, [&] { m_window.reset(); });
    m_input->submit();
    QVERIFY(!m_window);
}

void TestPasswordInput::compares()
{
    PasswordInput other;
    QVERIFY(m_input->isEmpty());
    QVERIFY(m_input->hasSameText(&other));
    type(Secret);
    QVERIFY(!m_input->isEmpty());
    QVERIFY(!m_input->hasSameText(&other));
    QVERIFY(m_input->hasSameText(m_input));
    QVERIFY(!m_input->hasSameText(nullptr));
}

void TestPasswordInput::tellsOfEdits()
{
    QSignalSpy edits(m_input, &PasswordInput::edited);
    type(u"ab"_s);
    QTest::keyClick(m_window.get(), Qt::Key_Backspace);
    QCOMPARE(edits.count(), 3);
    QTest::keyClick(m_window.get(), Qt::Key_Home);
    m_input->submit();
    m_input->wipe();
    QCOMPARE(edits.count(), 3);
}

void TestPasswordInput::submitsOnce()
{
    type(Secret);
    QSignalSpy sent(m_input, &PasswordInput::submitted);
    // Already forgotten when it arrives.
    connect(m_input, &PasswordInput::submitted, m_input, &PasswordInput::submit);
    QTest::keyClick(m_window.get(), Qt::Key_Enter);
    QTest::keyClick(m_window.get(), Qt::Key_Enter);
    QCOMPARE(sent.count(), 1);
}

void TestPasswordInput::edits()
{
    type(u"abXcd"_s);
    QTest::keyClick(m_window.get(), Qt::Key_Left);
    QTest::keyClick(m_window.get(), Qt::Key_Left);
    QTest::keyClick(m_window.get(), Qt::Key_Backspace);
    QTest::keyClick(m_window.get(), Qt::Key_Home);
    QTest::keyClick(m_window.get(), Qt::Key_Delete);
    QTest::keyClick(m_window.get(), Qt::Key_End);
    type(u"e"_s);
    QCOMPARE(content(), u"bcde"_s);

    type(u"abc"_s);
    QTest::keyClick(m_window.get(), Qt::Key_A, Qt::ControlModifier);
    type(u"x"_s);
    QCOMPARE(content(), u"x"_s);

    type(u"abc"_s);
    QTest::mouseDClick(m_window.get(), Qt::LeftButton, {}, {5, 15});
    type(u"y"_s);
    QCOMPARE(content(), u"y"_s);

    type(u"abc"_s);
    QTest::mouseClick(m_window.get(), Qt::LeftButton, {}, {0, 15});
    type(u"1"_s);
    QTest::mouseClick(m_window.get(), Qt::LeftButton, {}, {190, 15});
    type(u"2"_s);
    QCOMPARE(content(), u"1abc2"_s);
}

void TestPasswordInput::pastesButNeverCopies()
{
    QClipboard *clipboard = QGuiApplication::clipboard();
    clipboard->setText(u"from outside\n"_s);
    QTest::keyClick(m_window.get(), Qt::Key_V, Qt::ControlModifier);
    m_input->setShown(true);
    for (const Qt::Key key : {Qt::Key_C, Qt::Key_X}) {
        clipboard->setText(u"untouched"_s);
        QTest::keyClick(m_window.get(), Qt::Key_A, Qt::ControlModifier);
        QTest::keyClick(m_window.get(), key, Qt::ControlModifier);
        QCOMPARE(clipboard->text(), u"untouched"_s);
    }
    QCOMPARE(content(), u"from outside"_s);
}

void TestPasswordInput::takesTextFromInputMethods()
{
    QInputMethodEvent event;
    event.setCommitString(u"\u00e9\u044f"_s);
    QCoreApplication::sendEvent(m_input, &event);
    QCOMPARE(content(), u"\u00e9\u044f"_s);
}

void TestPasswordInput::replacesTextFromInputMethods_data()
{
    QTest::addColumn<QString>("commit");
    QTest::addColumn<int>("start");
    QTest::addColumn<int>("length");
    QTest::addColumn<QString>("expected");
    QTest::newRow("replace preceding") << u"X"_s << -1 << 1 << u"aX"_s;
    QTest::newRow("delete preceding") << QString() << -1 << 1 << u"a"_s;
    QTest::newRow("replace all") << u"X"_s << -2 << 2 << u"X"_s;
    QTest::newRow("clamp before beginning") << u"X"_s << -20 << 20 << u"X"_s;
}

void TestPasswordInput::replacesTextFromInputMethods()
{
    QFETCH(QString, commit);
    QFETCH(int, start);
    QFETCH(int, length);
    QFETCH(QString, expected);
    type(u"ab"_s);
    QInputMethodEvent event;
    event.setCommitString(commit, start, length);
    QCoreApplication::sendEvent(m_input, &event);
    QCOMPARE(content(), expected);

    type(u"ab"_s);
    m_input->setReadOnly(true);
    QCoreApplication::sendEvent(m_input, &event);
    m_input->setReadOnly(false);
    QCOMPARE(content(), u"ab"_s);
}

void TestPasswordInput::isNotReadableFromOutside_data()
{
    QTest::addColumn<bool>("shown");
    QTest::newRow("dots") << false;
    QTest::newRow("shown") << true;
}

void TestPasswordInput::isNotReadableFromOutside()
{
    QFETCH(const bool, shown);
    m_input->setShown(shown);
    type(Secret);

    const auto isSafe = [](const QVariant &value) {
        return !value.toString().contains(Secret) && !value.toString().contains(QChar(0x2022));
    };
    const QMetaObject *meta = m_input->metaObject();
    for (int i = 0; i < meta->propertyCount(); ++i)
        QVERIFY2(isSafe(meta->property(i).read(m_input)), meta->property(i).name());
    for (const Qt::InputMethodQuery query :
         {Qt::ImSurroundingText, Qt::ImCurrentSelection, Qt::ImTextBeforeCursor,
          Qt::ImTextAfterCursor, Qt::ImAnchorPosition, Qt::ImCursorPosition}) {
        QVERIFY(!m_input->inputMethodQuery(query).isValid());
    }
    QCOMPARE(m_input->inputMethodQuery(Qt::ImHints).toInt() & Qt::ImhSensitiveData,
             int(Qt::ImhSensitiveData));

    QAccessibleInterface *accessible = QAccessible::queryAccessibleInterface(m_input);
    QVERIFY(accessible);
    QCOMPARE(accessible->role(), QAccessible::EditableText);
    QVERIFY(accessible->state().passwordEdit);
    QCOMPARE(accessible->text(QAccessible::Description), u"Password"_s);
    for (const QAccessible::Text kind : {QAccessible::Name, QAccessible::Value, QAccessible::Help})
        QVERIFY(accessible->text(kind).isEmpty());
    if (QAccessibleTextInterface *text = accessible->textInterface())
        QVERIFY(text->text(0, text->characterCount()).isEmpty());

    // Nor is it told when it goes.
    m_input->wipe();
    type(Secret);
    m_input->submit();
    for (const QString &told : std::as_const(accessibleTexts))
        QVERIFY(told.isEmpty());
}

void TestPasswordInput::hasNoUndo()
{
    m_input->setShown(true);
    type(Secret);
    m_input->submit();
    QTest::keyClick(m_window.get(), Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(content(), QString());
    type(Secret);
    m_input->wipe();
    QTest::keyClick(m_window.get(), Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(content(), QString());
}

void TestPasswordInput::isWipedWhenHidden()
{
    type(Secret);
    m_input->setVisible(false);
    m_input->setVisible(true);
    QCOMPARE(content(), QString());
    type(Secret);
    m_window->contentItem()->setVisible(false);
    m_window->contentItem()->setVisible(true);
    QCOMPARE(content(), QString());
}

void TestPasswordInput::ignoresTypingWhenReadOnly()
{
    type(u"abc"_s);
    m_input->setReadOnly(true);
    QVERIFY(!m_input->inputMethodQuery(Qt::ImEnabled).toBool());
    type(u"d"_s);
    QTest::keyClick(m_window.get(), Qt::Key_Backspace);
    QTest::keyClick(m_window.get(), Qt::Key_Return);
    QCOMPARE(content(), QString());
    QVERIFY(m_input->hasActiveFocus());
    m_input->setReadOnly(false);
    QCOMPARE(content(), u"abc"_s);
}

void TestPasswordInput::showsDotsOrText()
{
    m_input->setReadOnly(true);
    m_window->contentItem()->forceActiveFocus();
    const QImage nothing = picture();
    m_input->setReadOnly(false);
    m_input->forceActiveFocus();
    type(u"abc"_s);
    m_window->contentItem()->forceActiveFocus();
    const QImage dots = picture();
    QVERIFY(dots != nothing);
    m_input->setShown(true);
    const QImage text = picture();
    QVERIFY(text != dots);
    m_input->setShown(false);
    QCOMPARE(picture(), dots);
    // Other letters give the same dots.
    m_input->wipe();
    m_input->forceActiveFocus();
    type(u"xyz"_s);
    m_window->contentItem()->forceActiveFocus();
    QCOMPARE(picture(), dots);
}

void TestPasswordInput::keepsTheCursorVisible()
{
    m_input->setShown(true);
    type(QString(80, u'm'));
    const auto cursor = [this] {
        return m_input->inputMethodQuery(Qt::ImCursorRectangle).toRectF();
    };
    QVERIFY(cursor().right() <= m_input->width() + 0.5);
    QTest::keyClick(m_window.get(), Qt::Key_Home);
    QCOMPARE(cursor().left(), 0);
    QTest::keyClick(m_window.get(), Qt::Key_End);
    m_input->wipe();
    QCOMPARE(cursor().left(), 0);
}

QTEST_MAIN(TestPasswordInput)
#include "tst_passwordinput.moc"
