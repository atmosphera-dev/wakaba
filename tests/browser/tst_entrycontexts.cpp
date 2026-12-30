// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// What the places of the windows keep, and for how long, with real pages.

#include "entrycontexts.h"

#include "alloyprofilebackend.h"
#include "idtext.h"
#include "profileholders.h"
#include "windowentries.h"
#include "windowfortests.h"

#include <QTemporaryDir>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

BrowsingContext *contextOf(const WindowEntries &window)
{
    return window.index(window.selectedRow())
            .data(WindowEntries::ContextRole)
            .value<BrowsingContext *>();
}

} // namespace

class TestEntryContexts : public QObject
{
    Q_OBJECT

public:
    explicit TestEntryContexts(Engine &engine) : m_engine(engine) { }

private:
    // The cookies of a new page in what is selected. It has set one more afterwards.
    std::optional<QString> cookiesIn(const WindowEntries &window, const QString &added = {})
    {
        BrowsingContext *context = contextOf(window);
        if (!context || !waitFor([&] { return context->isReady(); }))
            return std::nullopt;
        PageView view(m_window.contentItem());
        view.setSize({400, 300});
        view.setContext(context);
        view.setAddress(m_server.address(u"strict.html"_s));
        if (!waitFor([&] { return view.title() == u"Strict" && !view.isLoading(); }, 90000))
            return std::nullopt;
        run(&view,
            u"document.title = 'has ' + document.cookie;"
            "if ('%1') document.cookie = '%1; path=/'"_s.arg(added));
        if (!waitFor([&] { return view.title().startsWith(u"has"); }))
            return std::nullopt;
        // The server sets one, too, in every context.
        return view.title().sliced(3).remove(u"fromserver=1"_s).remove(u';').trimmed();
    }

    Engine &m_engine;
    PageServer m_server;
    QQuickWindow m_window;

private slots:
    void initTestCase()
    {
        m_window.resize(400, 300);
        m_window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&m_window));
    }

    void guestsAreApartAndEndWithTheirPlace()
    {
        QTemporaryDir folder;
        ProfileRegistry registry(folder.path());
        ProfileSessions sessions(registry, *m_engine.profiles());
        OpenEntries entries(entryContexts(m_engine, sessions));
        WindowEntries first(entries);
        WindowEntries second(entries);
        first.selectGuest();
        second.selectGuest();
        QCOMPARE(cookiesIn(first, u"stone=lava"_s), QString());
        QCOMPARE(cookiesIn(second), QString());
        // It is kept as long as the place is open, also while something else is selected.
        first.selectNoProfile();
        QCOMPARE(cookiesIn(first, u"stone=ash"_s), QString());
        QCOMPARE(cookiesIn(first), QString());
        first.selectGuest();
        QCOMPARE(cookiesIn(first), u"stone=lava"_s);

        const QPointer<BrowsingContext> before = contextOf(first);
        entries.end({first.selectedEntry()}, OpenEntries::End::Closed);
        QTRY_VERIFY(!before);
        first.selectGuest();
        QCOMPARE(cookiesIn(first), QString());
    }

    void profileIsTheSameInAllWindowsUntilItIsLocked()
    {
        QTemporaryDir folder;
        ProfileRegistry registry(folder.path());
        AlloyProfileBackend &backend = *m_engine.profiles();
        ProfileSessions sessions(registry, backend);
        OpenEntries entries(entryContexts(m_engine, sessions));
        ProfileHolders holders(entries, sessions, backend, backend);
        connect(&backend, &AlloyProfileBackend::contextChanged, &holders,
                &ProfileHolders::contextChanged);
        WindowEntries first(entries);
        auto second = std::make_unique<WindowEntries>(entries);
        connect(&sessions, &ProfileSessions::createFinished, &first,
                [&](ProfileSessions::CreateResult, const QUuid &id) {
                    first.select(EntryKind::Profile, id);
                });
        QString text = u"a trial"_s;
        holders.expectNew(first.window());
        QCOMPARE(sessions.create(u"home"_s, {}, Password::take(text)),
                 ProfileSessions::CreateResult::Created);
        const auto isOpen = [&] {
            return first.kind() == WindowEntries::Profile && first.selectedEntry() != 0;
        };
        QVERIFY(waitFor(isOpen, 60000));
        const QUuid home = first.profile();
        second->selectAs(first);
        QCOMPARE(contextOf(*second), contextOf(first));
        QCOMPARE(cookiesIn(first, u"stone=lava"_s), QString());
        QCOMPARE(cookiesIn(*second), u"stone=lava"_s);

        // One window goes, and the profile stays.
        entries.end({first.selectedEntry()}, OpenEntries::End::Closed);
        QTest::qWait(200);
        QCOMPARE(sessions.session(home)->state(), ProfileSession::State::Unlocked);
        QCOMPARE(cookiesIn(*second), u"stone=lava"_s);
        // The last one, and it is locked.
        second.reset();
        QVERIFY(waitFor([&] { return sessions.allLocked(); }, 60000));
        QVERIFY(!backend.context(home));
        QCOMPARE(entries.open(first.window(), EntryKind::Profile, home), 0);
    }
};

WAKABA_BROWSER_TEST_MAIN(TestEntryContexts)
#include "tst_entrycontexts.moc"
