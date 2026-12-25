// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

namespace wakaba {

class OpenPages;

// Where a page's cookies, storage and network state live, which is what makes a
// browsing mode. Every page view needs one; there is no default.
class BrowsingContext : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("The engine creates contexts")
    // Pages can only be opened once the context is ready.
    Q_PROPERTY(bool ready READ isReady NOTIFY readyChanged)

public:
    struct Native;

    // open() makes the context itself, once Alloy is initialized.
    explicit BrowsingContext(OpenPages *pages, QObject *parent);
    ~BrowsingContext() override;

    void open();

    bool isReady() const;
    const Native &native() const;

signals:
    void readyChanged();

private:
    std::unique_ptr<Native> d;
};

} // namespace wakaba
