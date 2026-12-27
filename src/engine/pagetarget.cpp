// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pagetarget.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>

#include <utility>

namespace wakaba {

QUrl webLink(const QString &address)
{
    const QUrl url(address);
    const bool isWeb = url.scheme() == u"http" || url.scheme() == u"https";
    return isWeb && url.isValid() ? url : QUrl();
}

PageTarget::PageTarget(QObject *parent) : QObject(parent) { }

PageTarget::~PageTarget()
{
    if (m_active)
        m_actions.ended();
}

void PageTarget::copy()
{
    if (m_place.canCopy)
        m_actions.copy();
}

void PageTarget::paste()
{
    if (m_place.canPaste)
        m_actions.paste();
}

void PageTarget::copyLink()
{
    if (hasLink())
        QGuiApplication::clipboard()->setText(QString::fromLatin1(m_place.link.toEncoded()));
}

void PageTarget::copyPicture()
{
    if (!m_place.hasPicture)
        return;
    m_actions.readPicture([](const QByteArray &png) {
        if (png.isEmpty())
            return;
        auto *content = new QMimeData;
        content->setData(QStringLiteral("image/png"), png);
        QGuiApplication::clipboard()->setMimeData(content);
    });
}

void PageTarget::close()
{
    if (!std::exchange(m_active, false))
        return;
    m_actions.ended();
    emit changed();
}

void PageTarget::ask(Place place, Actions actions)
{
    close();
    m_place = std::move(place);
    m_actions = std::move(actions);
    m_active = true;
    emit changed();
    emit asked();
}

void PageTarget::forget()
{
    close();
    m_place = {};
    m_actions = {};
    emit changed();
}

} // namespace wakaba
