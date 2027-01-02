// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// Wakaba's profiles without its screens, for test_profiles.py. Every line on standard
// input is a JSON object with a command in "do"; what happens is written the same way.

#include "activitywatcher.h"
#include "alloyprofilebackend.h"
#include "contexts.h"
#include "contexts_p.h"
#include "encryptedprofile.h"
#include "engine.h"
#include "pageview.h"
#include "platform.h"
#include "profilesessions.h"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QHash>
#include <QInputMethodEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaEnum>
#include <QQuickWindow>
#include <QSocketNotifier>
#include <QThreadPool>

#include <unistd.h>

#include <cstdio>
#include <utility>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

void tell(const QJsonObject &what)
{
    std::printf("%s\n", QJsonDocument(what).toJson(QJsonDocument::Compact).constData());
    std::fflush(stdout);
}

template <typename Enum>
QString nameOf(Enum value)
{
    return QString::fromLatin1(QMetaEnum::fromType<Enum>().valueToKey(int(value)));
}

// The test sends passwords scrambled, so that the only plain ones in this process are
// those that Wakaba and Alloy make.
QString descramble(const QString &hex)
{
    const QByteArray scrambled = QByteArray::fromHex(hex.toLatin1());
    QString text;
    text.reserve(scrambled.size() / 2);
    for (qsizetype i = 0; i + 1 < scrambled.size(); i += 2) {
        const auto unit = char16_t(quint8(scrambled[i]) << 8 | quint8(scrambled[i + 1]));
        text.append(QChar(char16_t(unit ^ 0x5a5a)));
    }
    return text;
}

void pressKey(PageView *view, int key, quint32 scanCode, const QString &text)
{
    view->forceActiveFocus();
    for (const auto type : {QEvent::KeyPress, QEvent::KeyRelease}) {
        QKeyEvent event(type, key, Qt::NoModifier, scanCode, 0, 0, text);
        QCoreApplication::sendEvent(view, &event);
    }
}

// Test-only access to the original SDK owner, without opening a second coordinator.
// makeContext and its completion run on browser UI, like the probe commands.
class NativeProfiles
{
public:
    AlloyCalls calls()
    {
        AlloyCalls calls = AlloyCalls::real();
        calls.makeContext = [this, make = calls.makeContext](CefRefPtr<AlloyProfile> profile,
                                                             AlloyCalls::Sites sites,
                                                             AlloyCalls::ContextReady ready) {
            make(profile, sites, [this, profile, ready](bool ok, CefRefPtr<CefRequestContext> context) {
                if (ok && context)
                    m_profiles.insert(context.get(), profile);
                ready(ok, context);
            });
        };
        return calls;
    }

    CefRefPtr<AlloyProfile> forContext(const BrowsingContext *context) const
    {
        return context ? m_profiles.value(context->native().context.get()) : nullptr;
    }

    void clear() { m_profiles.clear(); }

private:
    QHash<CefRequestContext *, CefRefPtr<AlloyProfile>> m_profiles;
};

class RawDeletionReply : public AlloyRecordDeletionCallback
{
public:
    explicit RawDeletionReply(QString token) : m_token(std::move(token)) { }

    void OnComplete(alloy_site_settings_result_t result, bool pending) override
    {
        tell({{"event"_L1, "raw forgotten"_L1},
              {"token"_L1, m_token},
              {"result"_L1, int(result)},
              {"files pending"_L1, pending}});
    }

private:
    const QString m_token;
    IMPLEMENT_REFCOUNTING(RawDeletionReply);
};

class Probe : public QObject
{
    Q_OBJECT

public:
    Probe(Engine &engine, NativeProfiles &native, const QString &directory)
        : m_engine(engine),
          m_native(native),
          m_registry(directory),
          m_sessions(m_registry, *engine.profiles())
    {
        AlloyProfileBackend *backend = engine.profiles();
        connect(backend, &AlloyProfileBackend::lockedByItself, this,
                [this](const QUuid &id, ProfileSession::LockReason reason) {
                    tell({{"event"_L1, "locked by itself"_L1}, {"reason"_L1, nameOf(reason)}});
                    m_sessions.backendLocked(id, reason);
                });
        connect(backend, &AlloyProfileBackend::changesLost, this,
                [] { tell({{"event"_L1, "changes lost"_L1}}); });
        connect(&m_sessions, &ProfileSessions::sessionChanged, this,
                [this](const QUuid &id) { tellState(id); });
        connect(&m_sessions, &ProfileSessions::createFinished, this,
                [this](ProfileSessions::CreateResult result, const QUuid &id) {
                    tell({{"event"_L1, "created"_L1},
                          {"result"_L1, nameOf(result)},
                          {"ms"_L1, m_clock.elapsed()},
                          {"folder"_L1, m_registry.folderOf(id)}});
                    listen();
                });
        connect(&m_sessions, &ProfileSessions::profilesChanged, this, &Probe::listen);
        listen();
        m_window.resize(400, 300);
        m_window.show();
    }

    ~Probe() override { qDeleteAll(m_views); }

    // Returns false when it is time to go.
    bool run(const QJsonObject &command)
    {
        const QString what = command["do"_L1].toString();
        const QString name = command["name"_L1].toString();
        const QUuid id = idOf(name);
        AlloyProfileBackend *backend = m_engine.profiles();
        if (what == "stop"_L1)
            return false;
        if (what == "all"_L1) {
            for (const QJsonValue item : command["commands"_L1].toArray()) {
                if (!run(item.toObject()))
                    return false;
            }
        } else if (what == "profiles"_L1) {
            QJsonArray list;
            for (const Profile &profile : m_registry.profiles())
                list.append(profile.handle);
            tell({{"event"_L1, "profiles"_L1}, {"profiles"_L1, list}});
        } else if (what == "create"_L1) {
            m_clock.start();
            const auto result = m_sessions.create(name, {}, password(command));
            if (result != ProfileSessions::CreateResult::Created)
                tell({{"event"_L1, "created"_L1}, {"result"_L1, nameOf(result)}});
        } else if (what == "unlock"_L1) {
            m_clock.start();
            m_sessions.session(id)->unlock(password(command));
        } else if (what == "change"_L1) {
            QString next = descramble(command["next"_L1].toString());
            const bool isStarted = m_sessions.changePassword(
                    id, password(command), Password::take(next),
                    [this, id](PasswordChange change) { tellChange(id, change); });
            if (!isStarted)
                tell({{"event"_L1, "changed"_L1}, {"result"_L1, "NotStarted"_L1}});
        } else if (what == "keep password"_L1) {
            // To prove that a search of the memory would find it.
            m_kept = descramble(command["password"_L1].toString());
            tell({{"event"_L1, "kept"_L1}});
        } else if (what == "lock"_L1) {
            m_clock.start();
            m_sessions.session(id)->lock(ProfileSession::LockReason::Kid);
        } else if (what == "lock directly"_L1) {
            // Past the session, which would only ask once.
            backend->lock(m_registry.folderOf(id), [](bool ok) {
                tell({{"event"_L1, "directly locked"_L1}, {"ok"_L1, ok}});
            });
        } else if (what == "open"_L1) {
            open(id, QUrl(command["url"_L1].toString()));
        } else if (what == "navigate"_L1) {
            m_views.last()->open(QUrl(command["url"_L1].toString()));
        } else if (what == "close pages"_L1) {
            qDeleteAll(std::exchange(m_views, {}));
        } else if (what == "pages"_L1) {
            tell({{"event"_L1, "pages"_L1},
                  {"context"_L1, backend->context(id) != nullptr},
                  {"views"_L1, m_views.size()}});
        } else if (what == "page"_L1) {
            const PageView *view = m_views.last();
            tell({{"event"_L1, "page"_L1},
                  {"own"_L1, view->isOwnPage()},
                  {"title"_L1, view->title()},
                  {"address"_L1, view->shownAddress()},
                  {"stopped"_L1, view->isStopped()},
                  {"loading"_L1, view->isLoading()}});
        } else if (what == "key"_L1) {
            pressKey(m_views.last(), Qt::Key_A, 38, u"a"_s);
        } else if (what == "enter"_L1) {
            pressKey(m_views.last(), Qt::Key_Return, 36, u"\r"_s);
        } else if (what == "input method"_L1) {
            // Only what has the keyboard gets these from Qt.
            m_views.last()->forceActiveFocus();
            QInputMethodEvent composing(u"x"_s, {});
            QCoreApplication::sendEvent(m_views.last(), &composing);
        } else if (what == "control"_L1) {
            // A control of ours beside the page, in a window that is watched.
            if (!m_watcher) {
                m_watcher = new ActivityWatcher(
                        &m_window,
                        [this, id] {
                            if (BrowsingContext *context = m_engine.profiles()->context(id))
                                context->noteActivity();
                        },
                        this);
            }
            QInputMethodEvent composing(u"x"_s, {});
            QCoreApplication::sendEvent(&m_control, &composing);
        } else if (what == "settings"_L1) {
            tellSettings(id);
        } else if (what == "set"_L1) {
            ProfileSettings settings;
            settings.autoLock.time = autoLockTimeFromText(command["time"_L1].toString());
            settings.autoLock.withComputer = command["withComputer"_L1].toBool();
            settings.popupNotice = command["popupNotice"_L1].toBool();
            settings.showSource = command["showSource"_L1].toBool(true);
            settings.homeDomains = command["homeDomains"_L1].toBool();
            settings.connectorLines = command["connectorLines"_L1].toBool(true);
            settings.startPage = command["startPage"_L1].toString();
            for (const QJsonValue &site : command["blocked"_L1].toArray())
                settings.sites.block(site.toString());
            for (const QJsonValue &site : command["allowed"_L1].toArray())
                settings.sites.allow(site.toString());
            tell({{"event"_L1, "set"_L1}, {"ok"_L1, backend->setSettings(id, settings)}});
        } else if (what == "records"_L1) {
            backend->list(id, [](const std::optional<QList<SiteRecord>> &records) {
                QJsonObject list;
                for (const SiteRecord &record : records.value_or(QList<SiteRecord>())) {
                    list.insert(record.site,
                                record.lastVisit ? QJsonValue(record.lastVisit->toMSecsSinceEpoch())
                                                 : QJsonValue());
                }
                tell({{"event"_L1, "records"_L1},
                      {"ok"_L1, records.has_value()},
                      {"records"_L1, list}});
            });
        } else if (what == "forget"_L1) {
            const QString token = command["token"_L1].toString();
            backend->forget(id, command["site"_L1].toString(), [token](bool ok) {
                tell({{"event"_L1, "forgotten"_L1}, {"ok"_L1, ok}, {"token"_L1, token}});
            });
        } else if (what == "forget all"_L1) {
            const QString token = command["token"_L1].toString();
            backend->forgetAll(id, [token](bool ok) {
                tell({{"event"_L1, "forgotten"_L1}, {"ok"_L1, ok}, {"token"_L1, token}});
            });
        } else if (what == "raw forget"_L1 || what == "raw forget all"_L1) {
            rawForget(id, command, what == "raw forget all"_L1);
        } else if (what == "decay"_L1) {
            setDecay(id, command["seconds"_L1].toInteger());
        } else if (what == "on close"_L1) {
            whenClosed(command);
        } else {
            tell({{"event"_L1, "unknown command"_L1}, {"do"_L1, what}});
        }
        return true;
    }

private:
    void tellChange(const QUuid &id, PasswordChange change)
    {
        const char *result = "Unknown";
        switch (change) {
        case PasswordChange::Done:
            result = "Done";
            break;
        case PasswordChange::WrongPassword:
            result = "WrongPassword";
            break;
        case PasswordChange::Failed:
            result = "Failed";
            break;
        case PasswordChange::Unknown:
            break;
        }
        // Whether the lock page is going to say it, because a lock has come.
        tell({{"event"_L1, "changed"_L1},
              {"result"_L1, QLatin1StringView(result)},
              {"on lock page"_L1, m_sessions.passwordChange(id).has_value()}});
    }

    void rawForget(const QUuid &id, const QJsonObject &command, bool all)
    {
        const auto profile = m_native.forContext(m_engine.profiles()->context(id));
        const QString token = command["token"_L1].toString();
        CefRefPtr<RawDeletionReply> reply = new RawDeletionReply(token);
        const bool accepted = profile
                && (all ? profile->DeleteAllSiteRecords(reply)
                        : profile->DeleteSiteRecord(command["url"_L1].toString().toStdString(),
                                                    reply));
        tell({{"event"_L1, "raw accepted"_L1}, {"token"_L1, token}, {"ok"_L1, accepted}});
    }

    void setDecay(const QUuid &id, qint64 seconds)
    {
        const auto profile = m_native.forContext(m_engine.profiles()->context(id));
        QThreadPool::globalInstance()->start([profile, seconds, self = QPointer(this)] {
            const bool ok =
                    profile && profile->SetDecaySettings(seconds, ALLOY_DECAY_SINCE_LAST_VISIT);
            if (self) {
                QMetaObject::invokeMethod(self, [ok, seconds] {
                    tell({{"event"_L1, "decay set"_L1}, {"ok"_L1, ok}, {"seconds"_L1, seconds}});
                });
            }
        });
    }

    void whenClosed(const QJsonObject &command)
    {
        const int index = command["view"_L1].toInt(m_views.size() - 1);
        if (index < 0 || index >= m_views.size()) {
            tell({{"event"_L1, "hook armed"_L1}, {"ok"_L1, false}});
            return;
        }
        const auto commands = command["commands"_L1].toArray();
        connect(
                m_views[index], &PageView::closed, this,
                [this, commands] {
                    tell({{"event"_L1, "close hook"_L1}});
                    for (const auto &next : commands)
                        run(next.toObject());
                },
                Qt::SingleShotConnection);
        tell({{"event"_L1, "hook armed"_L1}, {"ok"_L1, true}});
    }

    QUuid idOf(const QString &name) const
    {
        for (const Profile &profile : m_registry.profiles()) {
            if (profile.handle == name)
                return profile.id;
        }
        return {};
    }

    static Password password(const QJsonObject &command)
    {
        QString text = descramble(command["password"_L1].toString());
        return Password::take(text);
    }

    void listen()
    {
        for (const Profile &profile : m_registry.profiles()) {
            ProfileSession *session = m_sessions.session(profile.id);
            if (!session || m_listening.contains(profile.id))
                continue;
            m_listening.insert(profile.id, profile.handle);
            connect(session, &ProfileSession::unlockRefused, this,
                    [this] { tell({{"event"_L1, "refused"_L1}, {"ms"_L1, m_clock.elapsed()}}); });
            connect(session, &ProfileSession::lockFailed, this,
                    [] { tell({{"event"_L1, "lock failed"_L1}}); });
        }
    }

    void tellState(const QUuid &id)
    {
        const ProfileSession *session = m_sessions.session(id);
        if (!session)
            return;
        tell({{"event"_L1, "state"_L1},
              {"name"_L1, m_registry.profile(id)->handle},
              {"state"_L1, nameOf(session->state())},
              {"reason"_L1, nameOf(session->lockReason())},
              {"context"_L1, m_engine.profiles()->context(id) != nullptr},
              {"ms"_L1, m_clock.elapsed()}});
    }

    void tellSettings(const QUuid &id)
    {
        const std::optional<ProfileSettings> settings = m_engine.profiles()->settings(id);
        if (!settings) {
            tell({{"event"_L1, "settings"_L1}, {"ok"_L1, false}});
            return;
        }
        tell({{"event"_L1, "settings"_L1},
              {"ok"_L1, true},
              {"time"_L1, autoLockTimeToText(settings->autoLock.time)},
              {"withComputer"_L1, settings->autoLock.withComputer},
              {"popupNotice"_L1, settings->popupNotice},
              {"showSource"_L1, settings->showSource},
              {"homeDomains"_L1, settings->homeDomains},
              {"connectorLines"_L1, settings->connectorLines},
              {"startPage"_L1, settings->startPage},
              {"blocked"_L1, QJsonArray::fromStringList(settings->sites.blocked)},
              {"allowed"_L1, QJsonArray::fromStringList(settings->sites.allowed)}});
    }

    void open(const QUuid &id, const QUrl &address)
    {
        auto *view = new PageView(m_window.contentItem());
        view->setSize({400, 300});
        // Without a name, it is a page without a profile.
        view->setContext(id.isNull() ? m_engine.createNoProfileContext()
                                     : m_engine.profiles()->context(id));
        view->setAddress(address);
        m_views.append(view);
    }

    Engine &m_engine;
    NativeProfiles &m_native;
    ProfileRegistry m_registry;
    ProfileSessions m_sessions;
    QQuickWindow m_window;
    QQuickItem m_control{m_window.contentItem()};
    ActivityWatcher *m_watcher = nullptr;
    QList<PageView *> m_views;
    QHash<QUuid, QString> m_listening;
    QElapsedTimer m_clock;
    QString m_kept;
};

} // namespace

int main(int argc, char **argv)
{
    if (const auto exitCode = Engine::runHelperProcess(argc, argv))
        return *exitCode;
    platform::prepareProcess();
    QGuiApplication app(argc, argv);

    // profileprobe <directory> [seconds a site is remembered] [milliseconds until idle]
    const QStringList arguments = QCoreApplication::arguments();
    ProfileTimes times;
    if (const int seconds = arguments.value(2).toInt(); seconds > 0)
        times.siteMemory = std::chrono::seconds(seconds);
    if (const int milliseconds = arguments.value(3).toInt(); milliseconds > 0)
        times.idle = std::chrono::milliseconds(milliseconds);

    NativeProfiles native;
    Engine engine(std::make_unique<AlloyProfileBackend>(native.calls(), times));
    {
        // Commands wait in the pipe until Alloy is ready, except for those of a test
        // that wants them earlier.
        auto probe = std::make_unique<Probe>(engine, native, arguments.value(1));
        QObject::connect(&engine, &Engine::initialized,
                         [] { tell({{"event"_L1, "ready"_L1}, {"pid"_L1, getpid()}}); });
        if (!engine.start(argc, argv))
            return 1;

        QByteArray input;
        QSocketNotifier commands(STDIN_FILENO, QSocketNotifier::Read);
        QObject::connect(&commands, &QSocketNotifier::activated, [&] {
            char buffer[4096];
            const ssize_t count = read(STDIN_FILENO, buffer, sizeof(buffer));
            if (count <= 0) {
                QCoreApplication::quit();
                return;
            }
            input.append(buffer, count);
            for (qsizetype end = input.indexOf('\n'); end >= 0; end = input.indexOf('\n')) {
                const QByteArray line = input.first(end);
                input.remove(0, end + 1);
                if (!probe->run(QJsonDocument::fromJson(line).object())) {
                    commands.setEnabled(false);
                    QCoreApplication::quit();
                    return;
                }
            }
        });
        QGuiApplication::exec();
    }
    native.clear();
    // Whatever was going on, it is the engine that has to end it well.
    engine.stop();
    tell({{"event"_L1, "stopped"_L1}});
    return 0;
}

#include "profileprobe.moc"
