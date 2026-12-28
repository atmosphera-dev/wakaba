// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// The window of the program, with any kind of context, for the tests in Python. Every line
// on standard input is a JSON object with a command in "do"; answers are written the same way.

#include "alloyprofilebackend.h"
#include "contexts_p.h"
#include "openpages.h"
#include "windowtabs.h"
#include "windowfortests.h"

#include "include/alloy/alloy_request_context.h"

#include <QJsonArray>
#include <QPointer>
#include <QQmlComponent>
#include <QSignalSpy>
#include <QSocketNotifier>

#include <unistd.h>

#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <utility>
#include <vector>

using namespace wakaba;

namespace {

void tell(const QJsonObject &what)
{
    std::printf("%s\n", QJsonDocument(what).toJson(QJsonDocument::Compact).constData());
    std::fflush(stdout);
}

void tellLockFinished()
{
    tell({{"event"_L1, "locked"_L1}, {"ok"_L1, true}});
}

void tellLockAnswer(bool ok)
{
    tell({{"event"_L1, "lock answer"_L1}, {"ok"_L1, ok}});
    if (ok)
        tellLockFinished();
}

void unfoldSourceAttributes(SourceModel &source)
{
    const auto rows = source.rows();
    for (const auto &row : rows) {
        if (row.foldId && row.folded && kindOfFold(row.foldId) == FoldKind::Attributes)
            source.toggleFold(row.foldId);
    }
}

class InitializedContext : public CefRequestContextHandler
{
public:
    explicit InitializedContext(std::function<void(CefRefPtr<CefRequestContext>)> ready)
        : m_ready(std::move(ready))
    {
    }
    void OnRequestContextInitialized(CefRefPtr<CefRequestContext> context) override
    {
        std::exchange(m_ready, {})(context);
    }

private:
    std::function<void(CefRefPtr<CefRequestContext>)> m_ready;
    IMPLEMENT_REFCOUNTING(InitializedContext);
};

class ReadinessSink : public AlloyDataReadinessObserver
{
public:
    void OnDataReadinessChanged(CefRefPtr<AlloyDataReadiness>) override { }

private:
    IMPLEMENT_REFCOUNTING(ReadinessSink);
};

class Probe : public QObject
{
    Q_OBJECT

public:
    Probe(Engine &engine, const QString &profile)
        : m_engine(engine), m_profile(profile), m_component(&m_qml, "Wakaba", "BrowserWindow")
    {
        // A patience failure can be followed by successful native lock completion.
        connect(m_engine.profiles(), &AlloyProfileBackend::lockedByItself, this,
                [](const QUuid &, ProfileSession::LockReason reason) {
                    if (reason == ProfileSession::LockReason::None)
                        tellLockFinished();
                });
    }

    ~Probe() override
    {
        if (m_observedContext)
            AlloyObserveDataReadiness(m_observedContext, nullptr);
        m_observedContext = nullptr;
        m_observer = nullptr;
        for (const auto &[number, opened] : m_windows)
            delete opened.window.data();
        // The engine only waits for its own.
        if (!m_guestPages.isEmpty()) {
            QEventLoop closing;
            connect(&m_guestPages, &OpenPages::allClosed, &closing, &QEventLoop::quit);
            closing.exec();
        }
    }

    // Returns false when it is time to go. Commands are about the window with the number in
    // "window", which is 0 where only one is needed.
    bool run(const QJsonObject &command)
    {
        const QString what = command["do"_L1].toString();
        Opened &opened = m_windows[command["window"_L1].toInt()];
        QQuickWindow *window = opened.window;
        if (what == "stop"_L1)
            return false;
        if (what == "create profile"_L1) {
            QString password = u"correct horse battery"_s;
            m_engine.profiles()->create(m_profile, Password::take(password), [](bool ok) {
                tell({{"event"_L1, "created"_L1}, {"ok"_L1, ok}});
            });
        } else if (what == "lock profile"_L1) {
            m_engine.profiles()->lock(m_profile, &tellLockAnswer);
            tell({{"event"_L1, "locking"_L1},
                  {"context"_L1,
                   m_engine.profiles()->context(QUuid(QFileInfo(m_profile).fileName()))
                           != nullptr}});
        } else if (what == "observe"_L1) {
            observe(opened);
        } else if (what == "stop observing"_L1) {
            const bool unavailable = !AlloyGetDataReadiness(m_observedContext);
            const bool ok = AlloyObserveDataReadiness(m_observedContext, nullptr);
            m_observedContext = nullptr;
            m_observer = nullptr;
            tell({{"event"_L1, "stop observing"_L1},
                  {"ok"_L1, ok},
                  {"unavailable"_L1, unavailable}});
        } else if (what == "open"_L1) {
            // In place of the last one with this number.
            delete window;
            opened = open(command["mode"_L1].toString(), QUrl(command["url"_L1].toString()));
            if (command["stop"_L1].toBool())
                view(opened.window)->stop();
        } else if (what == "close"_L1) {
            close(opened);
        } else if (what == "left"_L1) {
            tellWhatIsLeft();
        } else if (what == "go on"_L1) {
            view(window)->open(QUrl(command["url"_L1].toString()),
                               QUrl(command["otherwise"_L1].toString()));
        } else if (what == "status"_L1) {
            const auto *page = view(window);
            tell({{"event"_L1, "status"_L1},
                  {"exists"_L1, opened.context && opened.context->isReady()},
                  {"blockingReady"_L1, blockingReady(opened.context)},
                  {"loading"_L1, page->isLoading()},
                  {"empty"_L1, page->isEmpty()},
                  {"stopped"_L1, page->isStopped()},
                  {"ownPage"_L1, page->isOwnPage()},
                  {"visible"_L1, page->isVisible()},
                  {"reader"_L1, window->property("livePage").value<LivePage *>() != nullptr},
                  {"address"_L1, page->shownAddress()},
                  {"title"_L1, page->title()},
                  {"tabs"_L1, window->findChild<WindowTabs *>()->rowCount()},
                  {"back"_L1, page->canGoBack()},
                  {"popupBlocked"_L1, window->findChild<WindowTabs *>()->isPopupBlocked()},
                  {"userPages"_L1, opened.context && !opened.context->native().pages->isEmpty()}});
        } else if (what == "stop page"_L1) {
            view(window)->stop();
        } else if (what == "reload"_L1) {
            view(window)->reload();
        } else if (what == "when drawn"_L1) {
            runWhenDrawn(view(window), command["text"_L1].toString());
        } else if (what == "new tab"_L1) {
            auto *tabs = window->findChild<WindowTabs *>();
            tabs->add();
            view(window)->open(QUrl(command["url"_L1].toString()));
        } else if (what == "close tab"_L1) {
            auto *tabs = window->findChild<WindowTabs *>();
            tabs->requestClose(tabs->activeTab());
        } else if (what == "click"_L1) {
            const QPoint place =
                    view(window)
                            ->mapToScene(QPointF(command["x"_L1].toInt(), command["y"_L1].toInt()))
                            .toPoint();
            QTest::mouseMove(window, place);
            QTest::mouseClick(window, Qt::LeftButton, {}, place);
        } else if (what == "source"_L1) {
            auto *live = window->property("livePage").value<LivePage *>();
            auto *source = live ? qobject_cast<SourceModel *>(live->sourceModel()) : nullptr;
            if (source && command["attributes"_L1].toBool())
                unfoldSourceAttributes(*source);
            tell({{"event"_L1, "source"_L1},
                  {"text"_L1, source ? sourceText(source->rows()) : QString()}});
        } else if (what == "notice"_L1) {
            const auto *notice = window->findChild<QQuickItem *>(u"unprotectedNotice"_s);
            tell({{"event"_L1, "notice"_L1},
                  {"text"_L1,
                   notice && notice->isVisible() ? notice->property("text").toString()
                                                 : QString()}});
        } else if (what == "link rules"_L1) {
            const auto lists = opened.context->isReady()
                    ? AlloyGetDataReadiness(opened.context->native().context)
                    : nullptr;
            const auto rules = lists ? lists->Get(ALLOY_DATA_PROVIDER_LOCAL_DATA_FILES) : nullptr;
            tell({{"event"_L1, "link rules"_L1},
                  {"ready"_L1, rules && rules->GetState() == ALLOY_DATA_READY}});
        } else if (what == "readiness"_L1) {
            const auto lists = opened.context->isReady()
                    ? AlloyGetDataReadiness(opened.context->native().context)
                    : nullptr;
            QJsonArray states;
            for (const auto provider :
                 {ALLOY_DATA_PROVIDER_ADBLOCK_DEFAULT_RESOURCES,
                  ALLOY_DATA_PROVIDER_ADBLOCK_FILTER_CATALOG, ALLOY_DATA_PROVIDER_ADBLOCK_FILTERS,
                  ALLOY_DATA_PROVIDER_LOCAL_DATA_FILES}) {
                const auto status = lists ? lists->Get(provider) : nullptr;
                states.append(status ? int(status->GetState()) : -1);
            }
            tell({{"event"_L1, "readiness"_L1}, {"states"_L1, states}});
        } else if (what == "context signals"_L1) {
            tellContextSignals(opened);
        } else if (what == "picture"_L1) {
            const bool ok = window->grabWindow().save(command["file"_L1].toString());
            tell({{"event"_L1, "picture"_L1}, {"ok"_L1, ok}});
        } else {
            tell({{"event"_L1, "unknown command"_L1}, {"do"_L1, what}});
        }
        return true;
    }

private:
    struct Opened;

    void observe(const Opened &opened)
    {
        const auto original = opened.context->native().context;
        const auto ready = [self = QPointer(this), original](auto context) {
            if (!self)
                return;
            self->m_observedContext = context;
            self->m_observer = new ReadinessSink;
            const bool ok = AlloyObserveDataReadiness(context, self->m_observer);
            tell({{"event"_L1, "observe"_L1},
                  {"ok"_L1, ok},
                  {"sharing"_L1, context->IsSharingWith(original)}});
        };
        // A separate wrapper owns its observer, so closing the browsing wrapper
        // does not clear this test registration before the native profile ends.
        m_observedContext =
                CefRequestContext::CreateContext(original, new InitializedContext(ready));
        if (!m_observedContext)
            tell({{"event"_L1, "observe"_L1}, {"ok"_L1, false}, {"sharing"_L1, false}});
    }

    struct ContextSignals
    {
        explicit ContextSignals(BrowsingContext *context)
            : ready(context, &BrowsingContext::readyChanged),
              unprotected(context, &BrowsingContext::unprotectedChanged)
        {
        }

        QSignalSpy ready;
        QSignalSpy unprotected;
    };

    struct Opened
    {
        QPointer<QQuickWindow> window;
        QPointer<BrowsingContext> context;
        std::shared_ptr<ContextSignals> publications;
    };

    static void tellContextSignals(const Opened &opened)
    {
        const auto &context = opened.context;
        const auto readiness = context && context->isReady()
                ? AlloyGetDataReadiness(context->native().context)
                : nullptr;
        tell({{"event"_L1, "context signals"_L1},
              {"ready"_L1, int(opened.publications->ready.count())},
              {"unprotected"_L1, int(opened.publications->unprotected.count())},
              {"health"_L1, readiness ? int(listsState(*readiness)) : -1}});
    }

    // Observation only: native navigation waiting is not implemented by this probe.
    static bool blockingReady(const BrowsingContext *context)
    {
        const auto readiness = context && context->isReady()
                ? AlloyGetDataReadiness(context->native().context)
                : nullptr;
        if (!readiness)
            return false;
        for (const auto provider :
             {ALLOY_DATA_PROVIDER_ADBLOCK_DEFAULT_RESOURCES,
              ALLOY_DATA_PROVIDER_ADBLOCK_FILTER_CATALOG, ALLOY_DATA_PROVIDER_ADBLOCK_FILTERS}) {
            const auto status = readiness->Get(provider);
            if (!status || status->GetState() != ALLOY_DATA_READY)
                return false;
        }
        return true;
    }

    BrowsingContext *createContext(const QString &mode)
    {
        if (mode == "profile"_L1)
            return m_engine.profiles()->context(QUuid(QFileInfo(m_profile).fileName()));
        if (mode == "no profile"_L1)
            return m_engine.createNoProfileContext();
        // Wakaba has no guest windows yet, so this is made here.
        auto native = std::make_unique<BrowsingContext::Native>();
        QEventLoop initialized;
        const auto ready = [&](auto context) {
            native->context = context;
            initialized.quit();
        };
        const auto pending = AlloyCreateMemoryRequestContext(new InitializedContext(ready));
        if (!pending)
            qFatal("The memory context could not be created");
        if (!native->context)
            initialized.exec();
        native->pages = &m_guestPages;
        return new BrowsingContext(std::move(native), &m_engine);
    }

    Opened open(const QString &mode, const QUrl &address)
    {
        BrowsingContext *context = createContext(mode);
        const auto publications = std::make_shared<ContextSignals>(context);
        QObject *object = m_component.createWithInitialProperties({
                {u"context"_s, QVariant::fromValue(context)},
                {u"address"_s, address},
        });
        auto *window = qobject_cast<QQuickWindow *>(object);
        if (!window)
            qFatal("The window can't be loaded: %s", qPrintable(m_component.errorString()));
        // That of a profile ends when it is locked.
        if (mode != "profile"_L1)
            context->endWith(window);
        return {window, context, publications};
    }

    // As the user does it.
    void close(const Opened &opened)
    {
        QQuickWindow *window = opened.window;
        if (opened.context->isReady())
            m_ended.push_back(opened.context->native().context);
        connect(window, &QWindow::visibleChanged, window, [window](bool visible) {
            if (!visible)
                window->deleteLater();
        });
        window->close();
    }

    // Of the contexts of closed windows: how many there still are, and how many somebody
    // still uses, one of us or Alloy for a page.
    void tellWhatIsLeft()
    {
        std::erase_if(m_ended, [](const auto &context) { return context->HasOneRef(); });
        int open = 0;
        for (const auto &[number, opened] : m_windows)
            open += opened.window ? 1 : 0;
        tell({{"event"_L1, "left"_L1},
              {"windows"_L1, open},
              {"contexts"_L1, m_engine.findChildren<BrowsingContext *>().size()},
              {"used"_L1, qsizetype(m_ended.size())}});
    }

    static PageView *view(const QQuickWindow *window)
    {
        return window->property("view").value<PageView *>();
    }

    Engine &m_engine;
    const QString m_profile;
    OpenPages m_guestPages;
    QQmlEngine m_qml;
    QQmlComponent m_component;
    std::map<int, Opened> m_windows;
    // Kept here to see when nobody else has them any more.
    std::vector<CefRefPtr<CefRequestContext>> m_ended;
    CefRefPtr<CefRequestContext> m_observedContext;
    CefRefPtr<ReadinessSink> m_observer;
};

} // namespace

// windowprobe <folder of the profile, named by its id> [initial address]
int main(int argc, char **argv)
{
    if (const auto exitCode = Engine::runHelperProcess(argc, argv))
        return *exitCode;
    platform::prepareProcess();
    QGuiApplication app(argc, argv);
    QGuiApplication::setQuitOnLastWindowClosed(false);

    Engine engine;
    {
        Probe probe(engine, QCoreApplication::arguments().value(1));
        QObject::connect(&engine, &Engine::initialized,
                         [] { tell({{"event"_L1, "ready"_L1}, {"pid"_L1, getpid()}}); });
        if (!engine.start(argc, argv))
            return 1;
        // Like the real command-line entry: ask before Engine::initialized.
        const QString initial = QCoreApplication::arguments().value(2);
        if (!initial.isEmpty())
            probe.run({{"do"_L1, "open"_L1}, {"mode"_L1, "no profile"_L1}, {"url"_L1, initial}});

        QByteArray input;
        QSocketNotifier commands(STDIN_FILENO, QSocketNotifier::Read);
        QObject::connect(&commands, &QSocketNotifier::activated, [&] {
            char buffer[4096];
            const ssize_t count = read(STDIN_FILENO, buffer, sizeof(buffer));
            if (count <= 0) {
                QCoreApplication::exit();
                return;
            }
            input.append(buffer, count);
            for (qsizetype end = input.indexOf('\n'); end >= 0; end = input.indexOf('\n')) {
                const QByteArray line = input.first(end);
                input.remove(0, end + 1);
                if (!probe.run(QJsonDocument::fromJson(line).object())) {
                    commands.setEnabled(false);
                    // Not quit(), which would ask the window, and that asks the page.
                    QCoreApplication::exit();
                    return;
                }
            }
        });
        QGuiApplication::exec();
    }
    engine.stop();
    tell({{"event"_L1, "stopped"_L1}});
    return 0;
}

#include "windowprobe.moc"
