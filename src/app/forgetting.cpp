// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "forgetting.h"

#include "openentries.h"

#include <QCoreApplication>
#include <QEvent>
#include <QQmlEngine>

namespace wakaba {

namespace {

// The first time takes away what was let go. The second can only begin when the first is done, and
// takes what was held by that.
constexpr int Rounds = 2;

} // namespace

Forgetting::Forgetting(OpenEntries &entries, QQmlEngine &engine, QObject *parent)
    : QObject(parent), m_engine(engine)
{
    m_soon.setSingleShot(true);
    m_soon.setInterval(0);
    connect(&m_soon, &QTimer::timeout, this, &Forgetting::goOn);
    // The window that they were in is only told to go after the last of them has ended.
    connect(&entries, &OpenEntries::ended, this, &Forgetting::forget);
}

void Forgetting::forget()
{
    // A sign from before says nothing about what was let go since.
    m_sign.clear();
    m_roundsLeft = Rounds;
    m_soon.start();
}

void Forgetting::goOn()
{
    if (!m_sign) {
        if (m_roundsLeft == 0) {
            emit forgotten();
            return;
        }
        --m_roundsLeft;
        // Tabs, downloads and lines of styles are deleted later, and hold their texts until then.
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        m_sign = new QObject;
        m_engine.newQObject(m_sign);
    }
    // Depending on Qt, this does all of it, or a step, or nothing while another time is under way.
    m_engine.collectGarbage();
    m_soon.start();
}

} // namespace wakaba
