// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "windowentries.h"

#include "contexts.h"
#include "idtext.h"

#include <QSignalSpy>
#include <QTest>

#include <map>
#include <memory>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

// Contexts that are only told apart. Unlocked profiles have one.
class Contexts : public QObject
{
public:
    EntryContexts source()
    {
        const auto make = [this] {
            ++made;
            return new BrowsingContext(nullptr, this);
        };
        return {make, make, [this](const QUuid &id) {
                    const auto found = m_profiles.find(id);
                    return found == m_profiles.end() ? nullptr : found->second.get();
                }};
    }
    void unlock(OpenEntries &entries, const QUuid &id)
    {
        m_profiles[id] = std::make_unique<BrowsingContext>(nullptr, this);
        entries.profileChanged(id);
    }
    // As the backend does it: the context is gone before anybody is told.
    void lock(OpenEntries &entries, const QUuid &id)
    {
        m_profiles.erase(id);
        entries.profileChanged(id);
    }
    BrowsingContext *of(const QUuid &id) const { return m_profiles.at(id).get(); }

    int made = 0;

private:
    std::map<QUuid, std::unique_ptr<BrowsingContext>> m_profiles;
};

struct Program
{
    Contexts contexts;
    OpenEntries entries{contexts.source()};
    const QUuid home = QUuid::createUuid();
    const QUuid school = QUuid::createUuid();
};

BrowsingContext *contextOf(const WindowEntries &window)
{
    return window.index(window.selectedRow())
            .data(WindowEntries::ContextRole)
            .value<BrowsingContext *>();
}

// What was waiting, for whoever opens it now.
QList<StartAddress> opened(WindowEntries &window)
{
    QList<StartAddress> links;
    const auto noted = QObject::connect(&window, &WindowEntries::linkOpened, &window,
                                        [&](const QUrl &address, const QUrl &otherwise,
                                            const QString &notAnAddress, qint64 started) {
                                            links << StartAddress{.address = {address, otherwise},
                                                                  .notAnAddress = notAnAddress,
                                                                  .started = started};
                                        });
    window.openLinks();
    QObject::disconnect(noted);
    return links;
}

} // namespace

class TestWindowEntries : public QObject
{
    Q_OBJECT

private slots:
    void beginsWithNoProfile()
    {
        Program p;
        WindowEntries window(p.entries);
        QCOMPARE(window.kind(), WindowEntries::NoProfile);
        QCOMPARE(window.profileId(), QString());
        QCOMPARE(window.rowCount(), 1);
        QCOMPARE(window.selectedRow(), 0);
        QVERIFY(contextOf(window));
        // It can't be closed.
        p.entries.end({window.selectedEntry()}, OpenEntries::End::Closed);
        QCOMPARE(window.rowCount(), 1);
    }

    // Line 1: both stay open, each with the entry that keeps its tabs.
    void switchingKeepsBothOpen()
    {
        Program p;
        p.contexts.unlock(p.entries, p.home);
        p.contexts.unlock(p.entries, p.school);
        WindowEntries window(p.entries);
        QSignalSpy selected(&window, &WindowEntries::selectionChanged);
        window.selectProfile(p.home);
        const EntryId home = window.selectedEntry();
        QVERIFY(home);
        QCOMPARE(selected.size(), 1);
        window.selectProfile(p.school);
        const EntryId school = window.selectedEntry();
        QVERIFY(school && school != home);
        window.selectProfile(p.home);
        QCOMPARE(window.selectedEntry(), home);
        QCOMPARE(window.rowCount(), 3);
        QCOMPARE(selected.size(), 3);
        QCOMPARE(contextOf(window), p.contexts.of(p.home));
        // The same one again changes nothing.
        window.selectProfile(p.home);
        QCOMPARE(selected.size(), 3);
    }

    // A link for a place that is open, or can be opened at once.
    void linkForAnOpenPlace()
    {
        Program p;
        p.contexts.unlock(p.entries, p.home);
        WindowEntries window(p.entries);
        const QUrl link(u"https://example.org/rocks"_s);
        QList<EntryId> told;
        connect(&window, &WindowEntries::linkWaitingChanged, this, [&] {
            if (window.isLinkWaiting())
                told << window.selectedEntry();
        });
        window.openLink(WindowEntries::Profile, p.home, link);
        QCOMPARE(window.profile(), p.home);
        // The place is there when somebody hears of the link, and it is given only once.
        QCOMPARE(told, QList<EntryId>{window.selectedEntry()});
        QVERIFY(told.first());
        const QList<StartAddress> expected{{.address = {link}}};
        QCOMPARE(opened(window), expected);
        QVERIFY(!window.isLinkWaiting());
        QCOMPARE(opened(window), QList<StartAddress>());
        window.openLink(WindowEntries::Guest, {}, link);
        QCOMPARE(window.kind(), WindowEntries::Guest);
        QCOMPARE(opened(window), expected);
        QCOMPARE(told.size(), 2);
    }

    void linkWaitsForAProfile()
    {
        Program p;
        WindowEntries window(p.entries);
        WindowEntries other(p.entries);
        const QUrl link(u"https://example.org/rocks"_s);
        window.openLink(WindowEntries::Profile, p.home, link);
        QCOMPARE(window.profile(), p.home);
        QCOMPARE(window.selectedEntry(), 0);
        QVERIFY(window.isLinkWaiting());
        // The lock page is chosen again, and another window shows it, too.
        window.selectProfile(p.home);
        other.selectAs(window);
        QVERIFY(!other.isLinkWaiting());
        // More of them, from outside.
        const StartAddress second{
                .address = {QUrl(u"https://b.example/"_s), QUrl(u"http://b.example/"_s)}};
        const StartAddress third{.notAnAddress = u"page.html"_s, .started = 7};
        window.addLink(second.address.first, second.address.otherwise);
        window.addLink({}, {}, third.notAnAddress, third.started);
        window.addLink({});
        // Nobody can open them yet.
        QCOMPARE(opened(window), QList<StartAddress>());
        // Another profile is unlocked, and then this one.
        p.contexts.unlock(p.entries, p.school);
        QVERIFY(window.isLinkWaiting() && !window.selectedEntry());
        p.contexts.unlock(p.entries, p.home);
        QVERIFY(window.selectedEntry());
        QCOMPARE(opened(window),
                 QList<StartAddress>({StartAddress{.address = {link}}, second, third}));
    }

    // Another program changes the place: then nobody has left the lock page.
    void linksWaitForTheirOwnPlace()
    {
        Program p;
        WindowEntries window(p.entries);
        const auto at = [](const QString &name) { return QUrl(u"https://"_s + name); };
        const Place home{EntryKind::Profile, p.home};
        const Place school{EntryKind::Profile, p.school};
        window.show(home);
        window.addLink(at(u"a"_s));
        window.show(school);
        QVERIFY(!window.isLinkWaiting());
        window.addLink(at(u"b"_s));
        window.show(home);
        window.addLink(at(u"c"_s));
        QVERIFY(window.isLinkWaiting());
        p.contexts.unlock(p.entries, p.home);
        QCOMPARE(opened(window),
                 QList<StartAddress>({{.address = {at(u"a"_s)}}, {.address = {at(u"c"_s)}}}));
        // The kid leaves the other one, and that is forgotten.
        window.selectProfile(p.school);
        QVERIFY(window.isLinkWaiting());
        window.selectGuest();
        window.selectProfile(p.school);
        QVERIFY(!window.isLinkWaiting());
        // Something that can't be a place changes nothing.
        window.show(Place{EntryKind::Profile});
        QCOMPARE(window.profile(), p.school);
    }

    // Only what waits for the place that the kid chooses is still wanted.
    void choosingForgetsAllOthers()
    {
        Program p;
        WindowEntries window(p.entries);
        const Place home{EntryKind::Profile, p.home};
        const Place school{EntryKind::Profile, p.school};
        const auto wait = [&] {
            window.show(home);
            window.addLink(QUrl(u"https://home.example"_s));
            window.show(school);
            window.addLink(QUrl(u"https://school.example"_s));
        };
        const auto isWaitingFor = [&](const Place &place) {
            window.show(place);
            return window.isLinkWaiting();
        };
        wait();
        window.selectProfile(p.home);
        QVERIFY(isWaitingFor(home));
        QVERIFY(!isWaitingFor(school));
        // Also when it is the place that is shown already.
        window.forgetLinks();
        wait();
        window.selectProfile(p.school);
        QVERIFY(isWaitingFor(school));
        QVERIFY(!isWaitingFor(home));
        // A third place forgets both.
        wait();
        window.selectNoProfile();
        QVERIFY(!isWaitingFor(home));
        QVERIFY(!isWaitingFor(school));
    }

    void leavingForgetsTheLink_data()
    {
        QTest::addColumn<int>("way");
        QTest::newRow("No profile") << 0;
        QTest::newRow("Guest") << 1;
        QTest::newRow("another profile") << 2;
        QTest::newRow("something in front") << 3;
        QTest::newRow("an entry with a question") << 4;
    }
    void leavingForgetsTheLink()
    {
        QFETCH(int, way);
        Program p;
        WindowEntries window(p.entries);
        const EntryId first = window.selectedEntry();
        window.openLink(WindowEntries::Profile, p.home, QUrl(u"https://example.org/"_s));
        QVERIFY(window.isLinkWaiting());
        switch (way) {
        case 0:
            window.selectNoProfile();
            break;
        case 1:
            window.selectGuest();
            break;
        case 2:
            window.selectProfile(p.school);
            break;
        case 3:
            window.forgetLinks();
            break;
        case 4:
            window.show(first);
            break;
        }
        QVERIFY(!window.isLinkWaiting());
        window.selectProfile(p.home);
        p.contexts.unlock(p.entries, p.home);
        QVERIFY(window.selectedEntry());
        QCOMPARE(opened(window), QList<StartAddress>());
    }

    // Line 2: another window has an entry of its own in the same context.
    void openProfileOpensInAnotherWindow()
    {
        Program p;
        p.contexts.unlock(p.entries, p.home);
        WindowEntries first(p.entries);
        WindowEntries second(p.entries);
        first.select(EntryKind::Profile, p.home);
        QCOMPARE(second.kind(), WindowEntries::NoProfile);
        QCOMPARE(second.rowCount(), 1);
        second.select(EntryKind::Profile, p.home);
        QVERIFY(first.selectedEntry() != second.selectedEntry());
        QCOMPARE(contextOf(first), contextOf(second));
        QCOMPARE(p.entries.ofProfile(p.home).size(), 2);
    }

    void lockedProfileIsSelectedButNotOpen()
    {
        Program p;
        WindowEntries window(p.entries);
        QSignalSpy selected(&window, &WindowEntries::selectionChanged);
        window.select(EntryKind::Profile, p.home);
        QCOMPARE(window.kind(), WindowEntries::Profile);
        QCOMPARE(window.profileId(), idToText(p.home));
        QCOMPARE(window.selectedEntry(), 0);
        QCOMPARE(window.selectedRow(), -1);
        QCOMPARE(selected.size(), 1);
        QVERIFY(!p.entries.isHeld(p.home));
        // Unlocking another one opens nothing here.
        p.contexts.unlock(p.entries, p.school);
        QCOMPARE(window.selectedEntry(), 0);
        p.contexts.unlock(p.entries, p.home);
        QVERIFY(window.selectedEntry());
        QCOMPARE(selected.size(), 2);
    }

    void unlockingOpensWhereverItIsShown()
    {
        Program p;
        WindowEntries first(p.entries);
        WindowEntries second(p.entries);
        WindowEntries other(p.entries);
        first.select(EntryKind::Profile, p.home);
        second.select(EntryKind::Profile, p.home);
        p.contexts.unlock(p.entries, p.home);
        QVERIFY(first.selectedEntry() && second.selectedEntry());
        QCOMPARE(other.rowCount(), 1);
    }

    // Lines 3 and 4, as far as they are about the window.
    void closingGoesOnWithNoProfile_data()
    {
        QTest::addColumn<bool>("guest");
        QTest::addColumn<bool>("selected");
        for (const bool guest : {false, true}) {
            for (const bool selected : {false, true}) {
                QTest::addRow("%s, %s", guest ? "guest" : "profile",
                              selected ? "selected" : "in the background")
                        << guest << selected;
            }
        }
    }

    void closingGoesOnWithNoProfile()
    {
        QFETCH(bool, guest);
        QFETCH(bool, selected);
        Program p;
        p.contexts.unlock(p.entries, p.home);
        p.contexts.unlock(p.entries, p.school);
        WindowEntries window(p.entries);
        WindowEntries other(p.entries);
        const auto selectIt = [&](WindowEntries &in) {
            in.select(guest ? EntryKind::Guest : EntryKind::Profile, guest ? QUuid() : p.home);
        };
        selectIt(window);
        selectIt(other);
        const EntryId closed = window.selectedEntry();
        if (!selected)
            window.select(EntryKind::Profile, p.school);
        const EntryId before = window.selectedEntry();
        p.entries.end({closed}, OpenEntries::End::Closed);
        QVERIFY(!p.entries.entry(closed));
        if (selected)
            QCOMPARE(window.kind(), WindowEntries::NoProfile);
        else
            QCOMPARE(window.selectedEntry(), before);
        // The other window still has it.
        QVERIFY(other.selectedEntry());
        QCOMPARE(p.entries.isHeld(p.home), !guest);
    }

    void eachGuestIsASessionOfItsOwn()
    {
        Program p;
        WindowEntries first(p.entries);
        WindowEntries second(p.entries);
        first.selectGuest();
        second.selectGuest();
        QVERIFY(contextOf(first) != contextOf(second));
        const EntryId before = first.selectedEntry();
        first.selectNoProfile();
        first.selectGuest();
        QCOMPARE(first.selectedEntry(), before);
        const int made = p.contexts.made;
        p.entries.end({before}, OpenEntries::End::Closed);
        first.selectGuest();
        QVERIFY(first.selectedEntry() != before);
        QCOMPARE(p.contexts.made, made + 1);
    }

    // Line 4: what a guest session kept is gone with it, and with nothing else.
    void contextEndsAfterThePagesOfItsEntry_data()
    {
        QTest::addColumn<bool>("windowGoes");
        QTest::newRow("guest is closed") << false;
        QTest::newRow("window is closed") << true;
    }

    void contextEndsAfterThePagesOfItsEntry()
    {
        QFETCH(bool, windowGoes);
        Program p;
        p.contexts.unlock(p.entries, p.home);
        auto window = std::make_unique<WindowEntries>(p.entries);
        WindowEntries other(p.entries);
        other.selectGuest();
        window->select(EntryKind::Profile, p.home);
        const QPointer<BrowsingContext> profile = contextOf(*window);
        window->selectNoProfile();
        const QPointer<BrowsingContext> noProfile = contextOf(*window);
        window->selectGuest();
        const QPointer<BrowsingContext> guest = contextOf(*window);
        const EntryId entry = window->selectedEntry();
        QStringList gone;
        connect(guest, &QObject::destroyed, this, [&] { gone << u"context"_s; });
        // As a repeater does it with the pages in a row.
        auto *view = new QObject(this);
        connect(view, &QObject::destroyed, this, [&] { gone << u"page"_s; });
        connect(&p.entries, &OpenEntries::ended, view, [&](const Entry &ended) {
            if (ended.id == entry)
                view->deleteLater();
        });
        if (windowGoes)
            window.reset();
        else
            p.entries.end({entry}, OpenEntries::End::Closed);
        QVERIFY(guest);
        QTRY_COMPARE(gone, QStringList({u"page"_s, u"context"_s}));
        QCOMPARE(noProfile.isNull(), windowGoes);
        QVERIFY(profile);
        QVERIFY(contextOf(other));
    }

    // Lines 7 and 8: it ends in all windows, and those that showed it show why.
    void lockingEndsItInAllWindows()
    {
        Program p;
        p.contexts.unlock(p.entries, p.home);
        p.contexts.unlock(p.entries, p.school);
        WindowEntries first(p.entries);
        WindowEntries second(p.entries);
        first.select(EntryKind::Profile, p.home);
        second.select(EntryKind::Profile, p.home);
        second.select(EntryKind::Profile, p.school);
        // Its pages have to go while the entry is still known, and all entries go together.
        QList<int> heldWhenGone;
        // Gone before the list is: the windows end what else is open when they go.
        const QObject whileListening;
        connect(&p.entries, &OpenEntries::ending, &whileListening,
                [&](const Entry &entry) { QVERIFY(p.entries.entry(entry.id)); });
        connect(&p.entries, &OpenEntries::ended, &whileListening,
                [&](const Entry &) { heldWhenGone << int(p.entries.ofProfile(p.home).size()); });
        p.contexts.lock(p.entries, p.home);
        QCOMPARE(heldWhenGone, QList<int>({0, 0}));
        QCOMPARE(first.kind(), WindowEntries::Profile);
        QCOMPARE(first.profileId(), idToText(p.home));
        QCOMPARE(first.selectedEntry(), 0);
        QCOMPARE(contextOf(second), p.contexts.of(p.school));
        QCOMPARE(second.rowCount(), 2);
    }

    // What was open belongs to the unlock before.
    void newUnlockDoesNotContinueAnOldEntry()
    {
        Program p;
        p.contexts.unlock(p.entries, p.home);
        WindowEntries window(p.entries);
        window.select(EntryKind::Profile, p.home);
        const EntryId before = window.selectedEntry();
        p.contexts.unlock(p.entries, p.home);
        QVERIFY(window.selectedEntry() && window.selectedEntry() != before);
        QCOMPARE(contextOf(window), p.contexts.of(p.home));
        QVERIFY(!p.entries.entry(before));
    }

    void closingAWindowLeavesTheOthersAlone()
    {
        Program p;
        p.contexts.unlock(p.entries, p.home);
        p.contexts.unlock(p.entries, p.school);
        auto first = std::make_unique<WindowEntries>(p.entries);
        WindowEntries second(p.entries);
        first->select(EntryKind::Profile, p.home);
        first->select(EntryKind::Profile, p.school);
        second.select(EntryKind::Profile, p.home);
        const WindowId gone = first->window();
        first.reset();
        QVERIFY(p.entries.inWindow(gone).isEmpty());
        QVERIFY(!p.entries.isHeld(p.school));
        QVERIFY(p.entries.isHeld(p.home));
        QCOMPARE(second.rowCount(), 2);
        QCOMPARE(p.entries.open(gone, EntryKind::Guest), 0);
    }

    // Line 10.
    void newWindowSelectsTheSame()
    {
        Program p;
        WindowEntries first(p.entries);
        first.select(EntryKind::Profile, p.home);
        WindowEntries locked(p.entries);
        locked.selectAs(first);
        QCOMPARE(locked.profileId(), first.profileId());
        QCOMPARE(locked.selectedEntry(), 0);
        first.selectGuest();
        WindowEntries guest(p.entries);
        guest.selectAs(first);
        QCOMPARE(guest.kind(), WindowEntries::Guest);
        QVERIFY(contextOf(guest) != contextOf(first));
    }

    void showsAnEntryThatHasAQuestion()
    {
        Program p;
        p.contexts.unlock(p.entries, p.home);
        WindowEntries window(p.entries);
        WindowEntries other(p.entries);
        window.select(EntryKind::Profile, p.home);
        other.selectGuest();
        const EntryId asking = window.selectedEntry();
        window.selectNoProfile();
        window.show(asking);
        QCOMPARE(window.selectedEntry(), asking);
        // Not one of another window.
        window.show(other.selectedEntry());
        QCOMPARE(window.selectedEntry(), asking);
    }
};

QTEST_GUILESS_MAIN(TestWindowEntries)
#include "tst_windowentries.moc"
