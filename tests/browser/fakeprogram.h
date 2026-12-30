// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "contexts.h"
#include "fakeprofiles.h"
#include "idtext.h"
#include "profileholders.h"
#include "siterecords.h"
#include "windowentries.h"

#include <QDir>
#include <QTemporaryDir>
#include <QTest>

#include <map>
#include <memory>

namespace wakaba {

class NoRecords : public SiteRecords
{
public:
    void list(const QUuid &, Listed listed) override { listed(QList<SiteRecord>()); }
    void details(const QUuid &, const QString &, Detailed detailed) override
    {
        detailed(std::nullopt);
    }
    void forget(const QUuid &, const QString &, Forgotten forgotten) override { forgotten(true); }
    void forgetAll(const QUuid &, Forgotten forgotten) override { forgotten(true); }
};

// The program without its windows and without Alloy. Profiles are real except for the
// encryption; each unlock has a new context, which only tells it apart.
class FakeProgram : public QObject
{
public:
    ~FakeProgram() override
    {
        backend.failsToLock = false;
        sessions.lockAll(ProfileSession::LockReason::Closing);
        if (!QTest::qWaitFor([this] { return sessions.allLocked(); }))
            qWarning("A profile is still open");
    }

    // A locked profile, as if it was made earlier.
    QUuid add(const QString &handle)
    {
        const QUuid id = registry.prepareNew().value();
        QDir().mkpath(registry.folderOf(id));
        backend.passwords[registry.folderOf(id)] = password;
        registry.add(id, handle);
        return id;
    }
    // As a window does it for the kid.
    bool startUnlocking(const WindowEntries &window, const QUuid &id, QString text = password)
    {
        if (!sessions.session(id)->unlock(Password::take(text)))
            return false;
        holders.expect(window.window(), id);
        return true;
    }
    bool unlock(WindowEntries &window, const QUuid &id)
    {
        window.select(EntryKind::Profile, id);
        return startUnlocking(window, id)
                && QTest::qWaitFor([&] { return window.selectedEntry() != 0; });
    }
    ProfileSession::State state(const QUuid &id) const
    {
        return sessions.sessionForLock(id)->state();
    }
    bool isUnlocked(const QUuid &id) const { return state(id) == ProfileSession::State::Unlocked; }
    bool becomesLocked(const QUuid &id) const
    {
        return QTest::qWaitFor([&] { return state(id) == ProfileSession::State::Locked; });
    }

    static inline const QString password = QStringLiteral("meow");

    QTemporaryDir directory;
    RememberingBackend backend;
    ProfileRegistry registry{directory.path()};
    ProfileSessions sessions{registry, backend};
    FakeSettingsStore settings{sessions};
    NoRecords records;

private:
    BrowsingContext *newContext() { return new BrowsingContext(nullptr, &m_all); }
    BrowsingContext *contextOf(const QUuid &id)
    {
        const ProfileSession *session = sessions.session(id);
        auto &context = m_contexts[id];
        if (!session || session->state() != ProfileSession::State::Unlocked)
            context.reset();
        else if (!context)
            context.reset(newContext());
        return context.get();
    }

    QObject m_all;
    std::map<QUuid, std::unique_ptr<BrowsingContext>> m_contexts;

public:
    OpenEntries entries{{[this] { return newContext(); }, [this] { return newContext(); },
                         [this](const QUuid &id) { return contextOf(id); }}};
    ProfileHolders holders{entries, sessions, settings, records};
};

} // namespace wakaba
