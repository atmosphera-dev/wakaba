// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fakeprofiles.h"
#include "passwordinput.h"
#include "profilesettingseditor.h"

#include <QInputMethodEvent>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>
#include <QtQml/qqmlextensionplugin.h>

#include <algorithm>
#include <functional>
#include <memory>

Q_IMPORT_QML_PLUGIN(Wakaba_UiPlugin)
Q_IMPORT_QML_PLUGIN(Wakaba_WindowPlugin)

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

// As the program connects its settings and its lock page.
const QByteArray page = R"(
import QtQuick
import Wakaba.Ui
import Wakaba.Window

Window {
    id: window
    required property ProfilesController controller
    property ProfileSettingsEditor settings: null

    width: 1440
    height: 900
    visible: true
    ShellView {
        id: shell
        anchors.fill: parent
        focus: true
        controller: window.controller
        places: Component {
            ProfileSettingsPage {
                visible: shell.place === PlaceButtons.Place.Settings
                controller: window.settings
                profiles: window.controller
                handle: shell.locked ? "" : window.controller.handle
            }
        }
    }
    function openSettings() { shell.place = PlaceButtons.Place.Settings }
}
)";

using Matches = std::function<bool(QQuickItem *)>;

void visit(QQuickItem *item, const Matches &matches, QList<QQuickItem *> &found)
{
    if (!item->isVisible())
        return;
    if (matches(item))
        found << item;
    for (QQuickItem *child : item->childItems())
        visit(child, matches, found);
}

} // namespace

// The password of a profile changes on the real pages, with typed passwords and a backend that
// stands in for the engine.
class TestPasswordWindows : public QObject
{
    Q_OBJECT

private:
    struct View
    {
        View(QQmlEngine &engine, FakeProfiles &fake, FakeSettingsStore &store)
            : controller(fake.sessions(), store)
        {
            controller.show(fake.controller()->selected());
            QQmlComponent component(&engine);
            component.setData(page, QUrl(u"qrc:/test/Page.qml"_s));
            window.reset(qobject_cast<QQuickWindow *>(component.createWithInitialProperties(
                    {{u"controller"_s, QVariant::fromValue(&controller)}})));
            if (!window)
                qFatal("%s", qPrintable(component.errorString()));
        }
        ~View() { window.reset(); }

        QList<QQuickItem *> all(const Matches &matches) const
        {
            QList<QQuickItem *> found;
            visit(window->contentItem(), matches, found);
            return found;
        }
        bool shows(const QString &text) const
        {
            return !all([&](QQuickItem *item) { return item->property("text") == text; }).isEmpty();
        }
        QQuickItem *button(const QString &text) const
        {
            return all([&](QQuickItem *item) {
                       return item->inherits("QQuickAbstractButton")
                               && item->property("text") == text;
                   })
                    .value(0);
        }
        // Keys do nothing before that.
        bool activate() const
        {
            window->requestActivate();
            return QTest::qWaitFor([this] { return window->isActive(); });
        }
        bool press(const QString &text) const
        {
            if (!QTest::qWaitFor([&] { return button(text) && button(text)->isEnabled(); }))
                return false;
            if (!activate())
                return false;
            button(text)->forceActiveFocus(Qt::TabFocusReason);
            QTest::keyClick(window.get(), Qt::Key_Space);
            return true;
        }
        // From the top to the bottom.
        QList<PasswordInput *> inputs() const
        {
            QList<PasswordInput *> result;
            for (QQuickItem *item : all([](QQuickItem *item) {
                     return qobject_cast<PasswordInput *>(item) != nullptr;
                 }))
                result << qobject_cast<PasswordInput *>(item);
            std::sort(result.begin(), result.end(), [](const auto *a, const auto *b) {
                return a->mapToScene(QPointF()).y() < b->mapToScene(QPointF()).y();
            });
            return result;
        }
        void type(int input, const QString &text) const
        {
            PasswordInput *field = inputs().at(input);
            field->forceActiveFocus(Qt::OtherFocusReason);
            QInputMethodEvent event;
            event.setCommitString(text);
            QCoreApplication::sendEvent(field, &event);
        }
        // On the lock page.
        bool unlock(const QString &password) const
        {
            if (!QTest::qWaitFor([this] { return inputs().size() == 1; }) || !activate())
                return false;
            type(0, password);
            QTest::keyClick(window.get(), Qt::Key_Return);
            return QTest::qWaitFor([this] {
                       return controller.unlockAttempt() != ProfilesController::UnlockChecking;
                   })
                    && !controller.isLocked();
        }
        bool openForm() const
        {
            return QMetaObject::invokeMethod(window.get(), "openSettings")
                    && press(u"Change password"_s)
                    && QTest::qWaitFor([this] { return inputs().size() == 3; });
        }
        void fill(const QString &current, const QString &next) const
        {
            QVERIFY(activate());
            QQuickItem *box =
                    all([](QQuickItem *item) { return item->inherits("QQuickCheckBox"); }).first();
            if (!box->property("checked").toBool())
                box->setProperty("checked", true);
            type(0, current);
            type(1, next);
            type(2, next);
            QTest::keyClick(window.get(), Qt::Key_Return);
        }
        bool isEmpty() const
        {
            const auto fields = inputs();
            return std::all_of(fields.begin(), fields.end(),
                               [](const PasswordInput *field) { return field->isEmpty(); });
        }

        ProfilesController controller;
        std::unique_ptr<QQuickWindow> window;
    };

    struct Setup
    {
        explicit Setup(bool canChange = true)
        {
            fake.backend().canChange = canChange;
            fake.add(u"school"_s, u"meow"_s);
            first = std::make_unique<View>(engine, fake, store);
            second = std::make_unique<View>(engine, fake, store);
        }
        bool unlock()
        {
            if (!first->unlock(u"meow"_s))
                return false;
            editor = std::make_unique<ProfileSettingsEditor>(store, first->controller.selected());
            for (const auto &view : {first.get(), second.get()})
                view->window->setProperty("settings", QVariant::fromValue(editor.get()));
            return editor->available();
        }

        QQmlEngine engine;
        FakeProfiles fake;
        FakeSettingsStore store{fake.sessions()};
        std::unique_ptr<ProfileSettingsEditor> editor;
        std::unique_ptr<View> first;
        std::unique_ptr<View> second;
    };

private slots:
    void init() { QTest::failOnWarning(QRegularExpression(u".*(TypeError|ReferenceError).*"_s)); }

    void changes()
    {
        Setup s;
        QVERIFY(s.unlock());
        const View &view = *s.first;
        QVERIFY(view.openForm());
        // A wrong one is said at its field, and the form stays.
        view.fill(u"wuff"_s, u"purr"_s);
        QVERIFY(view.isEmpty());
        QTRY_VERIFY(view.shows(u"The current password is wrong. Nothing changed."_s));
        QCOMPARE(view.inputs().size(), 3);
        QVERIFY(!view.controller.isLocked());
        QTRY_VERIFY(view.inputs().first()->hasActiveFocus());

        view.fill(u"meow"_s, u"purr"_s);
        QTRY_COMPARE(view.inputs().size(), 0);
        QVERIFY(view.shows(u"Profile settings"_s));
        QVERIFY(!view.controller.isLocked());
        QVERIFY(!s.second->controller.isLocked());
        // Nothing of it is left for the lock page of any window.
        s.fake.lockAll();
        for (const View *shown : {s.first.get(), s.second.get()}) {
            QTRY_COMPARE(shown->inputs().size(), 1);
            QVERIFY(!shown->shows(u"Your password was changed. Use the new one."_s));
        }
        QVERIFY(!view.unlock(u"meow"_s));
        QVERIFY(view.unlock(u"purr"_s));
    }

    void endsWithoutTheNewPassword_data()
    {
        QTest::addColumn<PasswordChange>("result");
        QTest::addColumn<QString>("said");
        QTest::addColumn<QString>("lockPage");
        QTest::newRow("failed") << PasswordChange::Failed
                                << u"The password was not changed. The old one still works."_s
                                << QString();
        QTest::newRow("unknown") << PasswordChange::Unknown
                                 << u"Wakaba can't tell whether the new password counts yet. Keep "
                                    "both until you have unlocked once."_s
                                 << u"Wakaba can't tell which password counts. Try the new one "
                                    "first, then the old one."_s;
    }

    void endsWithoutTheNewPassword()
    {
        QFETCH(PasswordChange, result);
        QFETCH(QString, said);
        QFETCH(QString, lockPage);
        Setup s;
        QVERIFY(s.unlock());
        s.fake.backend().changeEndsWith = result;
        QVERIFY(s.first->openForm());
        QVERIFY(s.second->openForm());
        s.first->fill(u"meow"_s, u"purr"_s);
        QTRY_VERIFY(s.first->shows(said));
        // The other window didn't ask.
        QVERIFY(!s.second->shows(said));
        s.fake.lockAll();
        for (const View *shown : {s.first.get(), s.second.get()}) {
            QTRY_COMPARE(shown->inputs().size(), 1);
            if (!lockPage.isEmpty())
                QVERIFY(shown->shows(lockPage));
        }
        QVERIFY(s.second->unlock(u"meow"_s));
    }

    // After some failures the engine can't go on with the profile, and it is locked at once.
    void lockedByTheChange_data()
    {
        QTest::addColumn<PasswordChange>("result");
        QTest::addColumn<QString>("advice");
        QTest::newRow("failed") << PasswordChange::Failed
                                << u"Your password was not changed. Use the old one."_s;
        QTest::newRow("unknown") << PasswordChange::Unknown
                                 << u"Wakaba can't tell which password counts. Try the new one "
                                    "first, then the old one."_s;
    }

    void lockedByTheChange()
    {
        QFETCH(PasswordChange, result);
        QFETCH(QString, advice);
        Setup s;
        QVERIFY(s.unlock());
        s.fake.backend().changeEndsWith = result;
        s.fake.backend().beforeChangeEnds = [&] {
            s.fake.lock(u"school"_s, int(ProfileSession::LockReason::Trouble));
        };
        QVERIFY(s.first->openForm());
        s.first->fill(u"meow"_s, u"purr"_s);
        for (const View *shown : {s.first.get(), s.second.get()}) {
            QTRY_VERIFY(shown->shows(advice));
            QTRY_COMPARE(shown->inputs().size(), 1);
            QVERIFY(shown->isEmpty());
        }
        // Here the old one is right in both cases. Trying the new one doesn't take the advice away.
        QVERIFY(!s.second->unlock(u"purr"_s));
        QVERIFY(s.second->shows(advice));
        QVERIFY(s.second->unlock(u"meow"_s));
        QTRY_VERIFY(!s.first->shows(advice));
    }

    // While it changes: the other window can't begin a second one, and both lock pages say how it
    // ended.
    void lockedInTheMiddle()
    {
        const QString advice = u"Your password was changed. Use the new one."_s;
        Setup s;
        QVERIFY(s.unlock());
        s.fake.setDelay(200);
        QVERIFY(s.first->openForm());
        QVERIFY(s.second->openForm());
        s.second->type(0, u"me"_s);
        s.first->fill(u"meow"_s, u"purr"_s);
        QVERIFY(s.first->controller.isChangingPassword());
        QVERIFY(s.second->controller.isChangingPassword());
        QTRY_VERIFY(s.second->isEmpty());
        QVERIFY(s.second->button(u"Changing..."_s));
        QVERIFY(!s.second->button(u"Changing..."_s)->isEnabled());
        s.fake.lockAll();
        for (const View *shown : {s.first.get(), s.second.get()}) {
            QTRY_VERIFY(shown->shows(advice));
            QTRY_COMPARE(shown->inputs().size(), 1);
            QVERIFY(shown->isEmpty());
        }
        QVERIFY(!s.second->unlock(u"meow"_s));
        QVERIFY(s.second->shows(advice));
        QVERIFY(s.second->unlock(u"purr"_s));
        QTRY_VERIFY(!s.first->shows(advice));
        // Nor after the next lock, which has nothing to do with it.
        s.fake.lockAll();
        QTRY_COMPARE(s.first->inputs().size(), 1);
        QVERIFY(!s.first->shows(advice));
    }

    void isOnlyOfferedWhereItWorks()
    {
        Setup s(false);
        QVERIFY(s.unlock());
        QMetaObject::invokeMethod(s.first->window.get(), "openSettings");
        QTRY_VERIFY(s.first->button(u"Change handle"_s));
        QVERIFY(!s.first->button(u"Change password"_s));
    }
};

QTEST_MAIN(TestPasswordWindows)
#include "tst_passwordwindows.moc"
