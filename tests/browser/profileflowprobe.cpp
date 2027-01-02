// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// Test-only external-memory target: drives the actual profiles window. Only
// scrambled password input and non-secret event names cross the pipe.
#include "pageinuse.h"

#include "browserwindows.h"
#include "platform.h"

#include <QSocketNotifier>

#include <unistd.h>

#include <cstdio>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

void tell(const QJsonObject &message)
{
    const QByteArray bytes = QJsonDocument(message).toJson(QJsonDocument::Compact);
    std::printf("%s\n", bytes.constData());
    std::fflush(stdout);
}

QString unscrambled(const QJsonValue &value)
{
    const QByteArray scrambled = QByteArray::fromHex(value.toString().toLatin1());
    QString text;
    text.reserve(scrambled.size() / 2);
    for (qsizetype i = 0; i + 1 < scrambled.size(); i += 2) {
        const auto unit = char16_t(quint8(scrambled[i]) << 8 | quint8(scrambled[i + 1]));
        text.append(QChar(char16_t(unit ^ 0x5a5a)));
    }
    return text;
}

Password passwordOf(const QJsonObject &command)
{
    QString text = unscrambled(command.value(u"password"_s));
    return Password::take(text);
}

class Probe : public QObject
{
public:
    Probe(Engine &engine, const QString &directory) : m_windows(&engine, directory)
    {
        m_shown = m_windows.openInitial();
        m_window = m_shown ? m_shown->window() : nullptr;
        if (!m_window || !QTest::qWaitForWindowExposed(m_window))
            qFatal("The profile flow probe window could not open");
        connect(m_shown->controller(), &ProfilesController::created, this, [this](const QUuid &id) {
            m_profile = id;
            tell({{u"event"_s, u"created"_s}});
        });
        connect(m_windows.sessions(), &ProfileSessions::createFinished, this,
                [this](auto, const QUuid &id) {
                    if (!m_profile.isNull() && id != m_profile)
                        tell({{u"event"_s, u"another created"_s}});
                });
        connect(m_windows.sessions(), &ProfileSessions::sessionChanged, this,
                [this](const QUuid &) { tellState(); });
        connect(m_windows.sessions(), &ProfileSessions::unlockRefused, this,
                [](const QUuid &) { tell({{u"event"_s, u"refused"_s}}); });
        connect(m_windows.sessions(), &ProfileSessions::changingPasswordChanged, this,
                [this](const QUuid &id) {
                    if (!m_windows.sessions()->isChangingPassword(id))
                        tellChange();
                });
        connect(m_windows.closing(), &EntryClosing::windowClosed, this,
                [] { tell({{u"event"_s, u"window closed"_s}}); });
        connect(m_windows.forgetting(), &Forgetting::forgotten, this,
                [] { tell({{u"event"_s, u"forgotten"_s}}); });
        connect(&m_windows, &BrowserWindows::allClosed, this, [] { QCoreApplication::exit(); });
    }

    void stop() { m_windows.quit(); }

    bool run(const QJsonObject &command)
    {
        const QString action = command.value(u"do"_s).toString();
        if (action == u"stop")
            return false;
        if (action == u"create") {
            Password secret = passwordOf(command);
            const auto inputs = prepareProfileForm(m_window, command.value(u"name"_s).toString());
            if (inputs.size() != 2)
                qFatal("The profile creation inputs are missing");
            typeSecret(inputs.first(), secret);
            typeSecret(inputs.last(), secret);
            secret.wipe();
            QTest::keyClick(m_window, Qt::Key_Return);
        } else if (action == u"lock") {
            m_windows.closing()->lockAll();
        } else if (action == u"another window") {
            m_windows.openAs(*m_shown);
            tell({{u"event"_s, u"windows"_s}, {u"open"_s, openIn()}});
        } else if (action == u"close profile") {
            m_shown->entries()->select(EntryKind::Profile, m_profile);
            m_windows.closing()->closeEntry(m_shown->entries()->selectedEntry());
        } else if (action == u"guest") {
            m_shown->entries()->selectGuest();
            tell({{u"event"_s, u"guest"_s}});
        } else if (action == u"close guest") {
            m_windows.closing()->closeEntry(m_shown->entries()->selectedEntry());
        } else if (action == u"use page") {
            usePageBehind(QUrl(command.value(u"address"_s).toString()));
        } else if (action == u"another profile") {
            QString text = u"another password"_s;
            m_windows.sessions()->create(command.value(u"name"_s).toString(), {},
                                         Password::take(text));
        } else if (action == u"use sites") {
            tell({{u"event"_s, u"used"_s}, {u"problem"_s, useSites(command)}});
        } else if (action == u"choose") {
            m_shown->entries()->select(EntryKind::Profile, m_profile);
            tell({{u"event"_s, u"windows"_s}, {u"open"_s, openIn()}});
        } else if (action == u"close window") {
            // The commands are for the other one from here on.
            BrowserWindow *closing = m_shown;
            m_shown = m_windows.windows().last();
            m_window = m_shown->window();
            closing->window()->close();
        } else if (action == u"windows") {
            tell({{u"event"_s, u"windows"_s}, {u"open"_s, openIn()}});
        } else if (action == u"unlock") {
            Password secret = passwordOf(command);
            const auto inputs = passwordInputs(m_window);
            if (inputs.size() != 1)
                qFatal("The profile unlock input is missing");
            typeSecret(inputs.first(), secret);
            secret.wipe();
            QTest::keyClick(m_window, Qt::Key_Return);
        } else if (action == u"change password") {
            Password current = passwordOf(command);
            QString text = unscrambled(command.value(u"next"_s));
            Password next = Password::take(text);
            changePassword(current, next);
            current.wipe();
            next.wipe();
            // In one go, or the change could have ended before the lock.
            if (command.value(u"lock"_s).toBool())
                m_windows.closing()->lockAll();
        } else if (action == u"keep password") {
            m_kept = passwordOf(command);
            tell({{u"event"_s, u"kept"_s}});
        } else {
            qFatal("The profile flow probe received an unknown command");
        }
        return true;
    }

private:
    // On the page for it, which is still open after a wrong password.
    void changePassword(const Password &current, const Password &next)
    {
        if (passwordInputs(m_window).size() != 3) {
            if (!waitFor([&] { return Program::pageOf(m_shown); })
                || !Program::openSettingsOf(m_shown, u"Change password"_s)
                || !waitFor([&] { return passwordInputs(m_window).size() == 3; })
                || !confirmPasswordWarning(m_window))
                qFatal("The page for a new password did not open");
        }
        const auto inputs = passwordInputs(m_window);
        typeSecret(inputs.at(0), current);
        typeSecret(inputs.at(1), next);
        typeSecret(inputs.at(2), next);
        QTest::keyClick(m_window, Qt::Key_Return);
        if (!m_windows.sessions()->isChangingPassword(m_profile))
            qFatal("The change of the password did not begin");
    }
    void tellChange()
    {
        // What the lock page says is known by now, and what the form says, too.
        const auto locked = m_windows.sessions()->passwordChange(m_profile);
        const bool isWrong = Window(m_window).itemWith(
                "text", u"The current password is wrong. Nothing changed."_s);
        tell({{u"event"_s, u"change ended"_s},
              {u"wrong"_s, isWrong},
              {u"locked"_s, locked.has_value()},
              {u"done"_s,
               locked ? *locked == PasswordChange::Done : passwordInputs(m_window).isEmpty()}});
    }

    // The page at this address has a link to the one that is meant, so nobody says here what
    // is searched for later.
    void usePageBehind(const QUrl &address)
    {
        const PageView *view = nullptr;
        QString problem = u"opening"_s;
        const auto isThere = [&](bool behind) {
            return waitFor([&] {
                view = Program::pageOf(m_shown);
                return view && !view->title().isEmpty() && !view->isLoading()
                        && (view->title() == u"Way in") != behind;
            });
        };
        if (waitFor([&] { return Program::pageOf(m_shown); }))
            Program::pageOf(m_shown)->open(address);
        if (isThere(false)) {
            wakaba::run(view, u"location = document.querySelector('a').href"_s);
            problem = isThere(true) ? usePage(m_shown) : u"following"_s;
        }
        tell({{u"event"_s, u"used"_s}, {u"problem"_s, problem}});
    }

    // One key after the other, into the field with this label in the settings.
    bool type(const QString &label, const QString &text)
    {
        QQuickItem *field = nullptr;
        const auto isThere = [&] {
            field = findItem(m_window->contentItem(), [&](QQuickItem *item) {
                return item->inherits("QQuickTextField") && item->property("label") == label;
            });
            return field != nullptr;
        };
        if (!waitFor(isThere))
            return false;
        field->forceActiveFocus(Qt::OtherFocusReason);
        for (const QChar letter : text)
            QTest::keyClick(m_window, letter.toLatin1());
        return field->property("text") == text;
    }
    bool addSite(const QString &label, const QString &site)
    {
        if (!type(label, site))
            return false;
        QTest::keyClick(m_window, Qt::Key_Return);
        return waitFor([&] { return Window(m_window).itemWith("text", site) != nullptr; });
    }
    QString sitesRow()
    {
        return u"Sites for %1"_s.arg(m_windows.sessions()->registry().profile(m_profile)->handle);
    }
    // Fills the lists of the profile in its settings, takes one site out again, goes to one that
    // is on neither list, and begins to type another one. Says what was not possible.
    QString useSites(const QJsonObject &command)
    {
        const auto word = [&](const QString &name) { return unscrambled(command.value(name)); };
        const QUrl wayIn(command.value(u"address"_s).toString());
        const Window shown(m_window);
        if (!waitFor([&] { return Program::pageOf(m_shown); })
            || !Program::openSettingsOf(m_shown, sitesRow()))
            return u"settings"_s;
        if (!addSite(u"Site to allow"_s, wayIn.host())
            || !addSite(u"Site to allow"_s, word(u"allowed"_s))
            || !addSite(u"Site to block"_s, word(u"blocked"_s))
            || !addSite(u"Site to block"_s, word(u"removed"_s)))
            return u"lists"_s;
        QQuickItem *remove =
                shown.itemWith("label", u"Remove %1 from blocked sites"_s.arg(word(u"removed"_s)));
        if (!remove)
            return u"remove"_s;
        remove->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(m_window, Qt::Key_Space);
        if (!waitFor([&] { return shown.itemWith("text", u"Undo"_s) != nullptr; }))
            return u"undo"_s;

        QQuickItem *shell = findItem(m_window->contentItem(), [](QQuickItem *item) {
            return item->metaObject()->indexOfSignal("placeLeft()") >= 0;
        });
        if (!shell || !QMetaObject::invokeMethod(shell, "placeLeft"))
            return u"back"_s;
        PageView *view = Program::pageOf(m_shown);
        view->open(wayIn);
        if (!waitFor([&] { return view->title() == u"Way in" && !view->isLoading(); }))
            return u"opening"_s;
        wakaba::run(view, u"location = document.querySelector('a').href"_s);
        // The page is in the source, too.
        const auto isRefused = [&] {
            const Window now(m_window);
            return view->isOwnPage() && !view->isLoading() && now.source()
                    && sourceText(now.source()->rows()).contains(u"Open in another profile"_s);
        };
        if (!waitFor(isRefused))
            return u"refusal"_s;
        if (!Program::openSettingsOf(m_shown, sitesRow())
            || !type(u"Site to allow"_s, word(u"typed"_s)))
            return u"typing"_s;
        return {};
    }

    // In how many windows the profile is open.
    int openIn() { return int(m_windows.entries()->ofProfile(m_profile).size()); }

    void tellState()
    {
        const auto *session = m_windows.sessions()->session(m_profile);
        if (!session)
            return;
        if (session->state() == ProfileSession::State::Locked)
            tell({{u"event"_s, u"locked"_s}});
        else if (session->state() == ProfileSession::State::Unlocked)
            tell({{u"event"_s, u"unlocked"_s}});
    }

    BrowserWindows m_windows;
    BrowserWindow *m_shown = nullptr;
    QQuickWindow *m_window = nullptr;
    QUuid m_profile;
    Password m_kept;
};

void stopProbe(QSocketNotifier &commands, Probe *probe)
{
    commands.setEnabled(false);
    if (probe)
        probe->stop();
    else
        QCoreApplication::exit();
}

} // namespace

int main(int argc, char **argv)
{
    if (const auto code = Engine::runHelperProcess(argc, argv))
        return *code;
    platform::prepareProcess();
    qputenv("QT_QUICK_BACKEND", "software");
    QGuiApplication app(argc, argv);
    QGuiApplication::setQuitOnLastWindowClosed(false);
    Engine engine;
    std::unique_ptr<Probe> probe;
    QObject::connect(&engine, &Engine::initialized, [&] {
        probe = std::make_unique<Probe>(engine, QCoreApplication::arguments().value(1));
        tell({{u"event"_s, u"ready"_s}, {u"pid"_s, getpid()}});
    });
    if (!engine.start(argc, argv))
        return 1;
    QByteArray input;
    QSocketNotifier commands(STDIN_FILENO, QSocketNotifier::Read);
    QObject::connect(&commands, &QSocketNotifier::activated, [&] {
        char buffer[4096];
        const ssize_t count = read(STDIN_FILENO, buffer, sizeof(buffer));
        if (count <= 0) {
            stopProbe(commands, probe.get());
            return;
        }
        input.append(buffer, count);
        for (qsizetype end = input.indexOf('\n'); end >= 0; end = input.indexOf('\n')) {
            const QByteArray line = input.first(end);
            input.remove(0, end + 1);
            if (!probe || !probe->run(QJsonDocument::fromJson(line).object())) {
                stopProbe(commands, probe.get());
                return;
            }
        }
    });
    QGuiApplication::exec();
    probe.reset();
    engine.stop();
    tell({{u"event"_s, u"stopped"_s}});
    return 0;
}
