// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "historywalk.h"

#include "devtoolsids.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <utility>

namespace wakaba {

using namespace Qt::StringLiterals;

void HistoryWalk::back(int steps)
{
    cancel();
    if (steps <= 0)
        return;
    m_steps = steps;
    send("Page.getNavigationHistory", "{}");
}

bool HistoryWalk::receive(const QByteArray &json)
{
    const int id = devtools::answeredId(json);
    if (id <= devtools::beforeHistoryWalk || id > devtools::beforeScriptWatch)
        return false;
    // Only the newest question counts, and there may be another answer after it.
    if (id != devtools::beforeHistoryWalk + m_lastId || m_steps == 0)
        return true;
    const int steps = std::exchange(m_steps, 0);
    const QJsonObject result = QJsonDocument::fromJson(json).object().value("result"_L1).toObject();
    const QJsonArray entries = result.value("entries"_L1).toArray();
    const int wanted = result.value("currentIndex"_L1).toInt(-1) - steps;
    if (wanted >= 0 && wanted < entries.size()) {
        m_entry = entries.at(wanted).toObject().value("id"_L1).toInt();
        // Alloy is still handing out this message, and allows no other one meanwhile.
        QMetaObject::invokeMethod(this, &HistoryWalk::go, Qt::QueuedConnection);
    }
    return true;
}

void HistoryWalk::go()
{
    if (const auto entry = std::exchange(m_entry, std::nullopt))
        send("Page.navigateToHistoryEntry", "{\"entryId\":" + QByteArray::number(*entry) + '}');
}

void HistoryWalk::cancel()
{
    m_steps = 0;
    m_entry.reset();
}

void HistoryWalk::send(const QByteArray &method, const QByteArray &params)
{
    const int id = devtools::beforeHistoryWalk + ++m_lastId;
    m_send("{\"id\":" + QByteArray::number(id) + ",\"method\":\"" + method
           + "\",\"params\":" + params + '}');
}

} // namespace wakaba
