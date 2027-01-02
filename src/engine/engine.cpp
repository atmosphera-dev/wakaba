// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "engine.h"

#include "alloyprofilebackend.h"
#include "clipboardbridge.h"
#include "clipboardwait.h"
#include "contexts.h"
#include "listfiles.h"
#include "messagepump.h"
#include "openpages.h"
#include "ownpages.h"
#include "platform.h"
#include "pointingdevices.h"
#include "privatefolder.h"
#include "savetarget.h"
#include "profilepreferences.h"

#include "include/cef_api_hash.h"
#include "include/cef_app.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QTimer>

#include <algorithm>
#include <cstdio>
#include <functional>

namespace wakaba {

using namespace std::chrono_literals;

namespace {

// A page that is slow to say goodbye is closed anyway after this.
constexpr auto closingPatience = 3s;

bool libraryFits()
{
    const char *hash = cef_api_hash(CEF_API_VERSION, 0);
    return hash && qstrcmp(hash, CEF_API_HASH_PLATFORM) == 0;
}

bool isHelper(int argc, char **argv)
{
    return std::any_of(argv, argv + argc,
                       [](const char *argument) { return qstrncmp(argument, "--type=", 7) == 0; });
}

// Adds to the values that a switch has already.
void addTo(CefRefPtr<CefCommandLine> commandLine, const char *name, const char *value)
{
    const std::string before = commandLine->GetSwitchValue(name).ToString();
    commandLine->AppendSwitchWithValue(name, before.empty() ? value : before + ',' + value);
}

class App : public CefApp, public CefBrowserProcessHandler
{
public:
    App(MessagePump *pump, std::function<void()> initialized)
        : m_pump(pump), m_initialized(std::move(initialized))
    {
    }

    // The folder with the filter lists. Without one Alloy blocks no ads and trackers. It
    // doesn't start with one that can't be used.
    void setLists(const QString &folder) { m_lists = folder; }
    // See platform::displayBackend().
    void setDisplayBackend(const QByteArray &backend) { m_displayBackend = backend; }

    CefRefPtr<CefBrowserProcessHandler> GetBrowserProcessHandler() override { return this; }

    void OnBeforeCommandLineProcessing(const CefString &processType,
                                       CefRefPtr<CefCommandLine> commandLine) override
    {
        // Helper processes get theirs from the browser process.
        if (!processType.empty())
            return;
        commandLine->AppendSwitchWithValue("ozone-platform", m_displayBackend.toStdString());
        addTo(commandLine, "blink-settings",
              engineSettingOf(PointingDevices::present()).constData());
        commandLine->AppendSwitch("disable-gpu");
        commandLine->AppendSwitch("disable-gpu-compositing");
        // Alloy's own blocker would drop popups without telling us.
        commandLine->AppendSwitch("disable-popup-blocking");
        if (!m_lists.isEmpty())
            commandLine->AppendSwitchWithValue("alloy-data-dir", m_lists.toStdString());
        // Alloy would keep a copy of the lists in every password profile. While it writes
        // that, the window stands still, for minutes on a slow disk. Reading the lists
        // themselves takes less than a second.
        addTo(commandLine, "disable-features", "AdblockDATCache");
    }

    void OnRegisterCustomSchemes(CefRawPtr<CefSchemeRegistrar> registrar) override
    {
        OwnPages::registerScheme(registrar);
        StartPage::registerScheme(registrar);
    }

    void OnRegisterCustomPreferences(cef_preferences_type_t type,
                                     CefRawPtr<CefPreferenceRegistrar> registrar) override
    {
        profilepreferences::add(type, registrar);
    }

    void OnContextInitialized() override { m_initialized(); }

    void OnScheduleMessagePumpWork(int64_t delayMs) override
    {
        m_pump->scheduleWork(std::chrono::milliseconds(delayMs));
    }

private:
    MessagePump *m_pump;
    std::function<void()> m_initialized;
    QString m_lists;
    QByteArray m_displayBackend;

    IMPLEMENT_REFCOUNTING(App);
};

class HelperApp : public CefApp
{
public:
    // The first thing that Alloy asks for after it has set up the signals of the process.
    void OnBeforeCommandLineProcessing(const CefString &, CefRefPtr<CefCommandLine>) override
    {
        platform::leaveEndToProgram();
    }

    // The same ones as in the browser process.
    void OnRegisterCustomSchemes(CefRawPtr<CefSchemeRegistrar> registrar) override
    {
        OwnPages::registerScheme(registrar);
        StartPage::registerScheme(registrar);
    }

private:
    IMPLEMENT_REFCOUNTING(HelperApp);
};

CefSettings engineSettings()
{
    CefSettings settings;
    // Alloy would end the program at once, without saving.
    settings.disable_signal_handlers = true;
    settings.windowless_rendering_enabled = true;
    settings.external_message_pump = true;
    // Switches given to Wakaba never reach Alloy: some would turn off the
    // sandbox or open a debugging port.
    settings.command_line_args_disabled = true;
    // No log, in any build. Without this one is written next to the program.
    settings.log_severity = LOGSEVERITY_DISABLE;
    // cache_path stays empty, which keeps the whole process off the disk.
    return settings;
}

} // namespace

struct Engine::Private
{
    MessagePump pump{[] {
        CefDoMessageLoopWork();
        platform::handleEngineEvents();
    }};
    OpenPages pages;
    std::unique_ptr<AlloyProfileBackend> profiles;
    CefRefPtr<App> app;
    std::unique_ptr<ClipboardBridge> clipboard;
    std::unique_ptr<ClipboardWait> clipboardWait;
    // What arrives while the user is asked where to save it, for example.
    std::unique_ptr<PrivateFolder> temporary;
    QString usualTemporary;
    bool running = false;
    bool initialized = false;
};

std::optional<int> Engine::runHelperProcess(int argc, char **argv)
{
    // Alloy would copy the arguments of the program itself, too, and let go of them.
    if (!isHelper(argc, argv))
        return std::nullopt;
    // The program itself says so when it starts the engine.
    if (!libraryFits())
        return 1;
    const int exitCode = CefExecuteProcess(CefMainArgs(argc, argv), new HelperApp, nullptr);
    return exitCode < 0 ? std::nullopt : std::optional(exitCode);
}

Engine::Engine(QObject *parent) : Engine(std::make_unique<AlloyProfileBackend>(), parent) { }

Engine::Engine(std::unique_ptr<AlloyProfileBackend> profiles, QObject *parent)
    : QObject(parent), d(std::make_unique<Private>())
{
    d->profiles = std::move(profiles);
    d->app = new App(&d->pump, [this] {
        // Otherwise these events would wait for the pump's timer.
        const std::vector<int> sources = platform::engineEventSources();
        for (const int source : sources)
            d->pump.watch(source);
        d->clipboardWait = ClipboardWait::create(sources);
        d->initialized = true;
        d->profiles->start();
        emit initialized();
    });
}

Engine::~Engine()
{
    stop();
}

bool Engine::start(int argc, char **argv)
{
    if (!libraryFits()) {
        std::fputs("The Alloy library next to Wakaba is not the version it was built for.\n",
                   stderr);
        return false;
    }
    SaveTarget::cleanCache();
    d->usualTemporary = QDir::tempPath();
    d->temporary = std::make_unique<PrivateFolder>(d->usualTemporary);
    if (d->temporary->path().isEmpty())
        return false;
    platform::setTemporaryFolder(d->temporary->path());
    d->app->setLists(usableListsBeside(QCoreApplication::applicationFilePath(),
                                       QByteArrayLiteral(WAKABA_LISTS_CHECKSUM)));
    const QByteArray backend = platform::displayBackend(QProcessEnvironment::systemEnvironment());
    d->app->setDisplayBackend(backend);
    d->running = CefInitialize(CefMainArgs(argc, argv), engineSettings(), d->app, nullptr);
    if (d->running)
        d->clipboard = ClipboardBridge::create(backend);
    return d->running;
}

void Engine::stop()
{
    if (!d->running)
        return;
    d->running = false;

    if (!d->pages.isEmpty()) {
        QEventLoop closing;
        connect(&d->pages, &OpenPages::allClosed, &closing, &QEventLoop::quit);
        QTimer::singleShot(closingPatience, &closing, [this] { d->pages.closeNow(); });
        closing.exec();
    }

    d->clipboard.reset();
    // Closes the pages of the profiles, too.
    d->profiles->finish();
    d->profiles.reset();
    qDeleteAll(findChildren<BrowsingContext *>(Qt::FindDirectChildrenOnly));
    // Lets Alloy see that the last contexts are gone before it shuts down.
    CefDoMessageLoopWork();
    d->pump.stopWatching();
    d->clipboardWait.reset();
    CefShutdown();
    platform::setTemporaryFolder(d->usualTemporary);
    d->temporary.reset();
}

AlloyProfileBackend *Engine::profiles() const
{
    return d->profiles.get();
}

BrowsingContext *Engine::createNoProfileContext()
{
    return startContext(new BrowsingContext(&d->pages, this));
}

BrowsingContext *Engine::createGuestContext()
{
    return startContext(new BrowsingContext(&d->pages, this, BrowsingContext::Mode::Guest));
}

BrowsingContext *Engine::startContext(BrowsingContext *context)
{
    if (d->initialized)
        context->open();
    else
        connect(this, &Engine::initialized, context, &BrowsingContext::open);
    return context;
}

} // namespace wakaba
