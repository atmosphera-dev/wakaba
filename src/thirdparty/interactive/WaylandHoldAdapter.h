// SPDX-License-Identifier: LGPL-3.0-or-later
#pragma once

#include <QObject>
#include <memory>

namespace InterActive {

class WaylandHoldAdapter final : public QObject
{
    Q_OBJECT

public:
    static WaylandHoldAdapter *instance();
    ~WaylandHoldAdapter() override;
    void ensureConnected();

signals:
    void holdBegan(quint32 wireTimeMs, quint32 fingers);
    void holdEnded(quint32 wireTimeMs, bool cancelled);

private:
    explicit WaylandHoldAdapter(QObject *parent);
    void shutdown();

    struct Connection;
    std::unique_ptr<Connection> m_connection;
    bool m_shuttingDown = false;
};

} // namespace InterActive
