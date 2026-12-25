// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>

#include <memory>
#include <optional>

namespace wakaba {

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
    // Stops the engine if that was not done.
    ~Engine() override;

    bool start(int argc, char **argv);

    // Shuts Alloy down. It can't be started again.
    void stop();

signals:
    void initialized();

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace wakaba
