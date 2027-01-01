// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>

#include <memory>
#include <optional>

namespace wakaba {

class AlloyProfileBackend;
class BrowsingContext;

// Starts and stops Alloy, once per process. Everything in this directory
// belongs to the GUI thread unless it says otherwise.
class Engine : public QObject
{
    Q_OBJECT

public:
    // To be called first in main. Alloy starts this same program again for its
    // helper processes; a value is the exit code of such a process, or of one
    // whose Alloy library doesn't fit this program.
    static std::optional<int> runHelperProcess(int argc, char **argv);

    explicit Engine(QObject *parent = nullptr);
    // For tests, with a backend that has other times.
    explicit Engine(std::unique_ptr<AlloyProfileBackend> profiles, QObject *parent = nullptr);
    // Stops the engine if that was not done.
    ~Engine() override;

    // The filter lists have to be next to the program. Without them the engine starts, too;
    // see BrowsingContext::isUnprotected().
    bool start(int argc, char **argv);

    // Waits until all pages are closed and all profiles locked, ends every context
    // and shuts Alloy down. It can't be started again. The page views have to be gone already.
    void stop();

    // A new context without a profile: nothing is stored, not even in memory, and every
    // new page gets fresh network state. It stays until the engine stops, with all that
    // Alloy has for it, unless it is told whom it is for; see BrowsingContext::endWith().
    BrowsingContext *createNoProfileContext();

    // A separate memory-only session. Its pages share cookies and site storage until
    // the context and its last page end. Tell it which window it ends with.
    BrowsingContext *createGuestContext();

    // Keeps the password profiles, encrypted. What is asked of it before Alloy is
    // initialized waits until then. Null after stop().
    AlloyProfileBackend *profiles() const;

signals:
    void initialized();

private:
    BrowsingContext *startContext(BrowsingContext *context);

    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace wakaba
