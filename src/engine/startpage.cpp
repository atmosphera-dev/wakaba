// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "startpage.h"

#include "localpage.h"

#include <QMutexLocker>

#include <utility>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

constexpr auto scheme = "page"_L1;
constexpr auto host = "start"_L1;

} // namespace

QUrl StartPage::address()
{
    return QUrl(scheme + "://"_L1 + host + u'/');
}

bool StartPage::isNear(const QUrl &address)
{
    return address.scheme() == scheme;
}

void StartPage::registerScheme(CefRawPtr<CefSchemeRegistrar> registrar)
{
    // With a host in it, so that the names of the files beside the page can be short. Not
    // isolated: the page has an origin of its own, which couldn't use such files either.
    registrar->AddCustomScheme(scheme.data(),
                               CEF_SCHEME_OPTION_STANDARD | CEF_SCHEME_OPTION_CORS_ENABLED);
}

bool StartPage::setUsual(const QByteArray &html, const QByteArray &picture)
{
    const QMutexLocker lock(&m_mutex);
    const bool isOther = m_usual != html || m_picture != picture;
    m_usual = html;
    m_picture = picture;
    return isOther;
}

bool StartPage::setSaved(const QByteArray &html)
{
    const QMutexLocker lock(&m_mutex);
    return std::exchange(m_saved, html) != html;
}

void StartPage::clear()
{
    const QMutexLocker lock(&m_mutex);
    m_usual.clear();
    m_saved.clear();
    m_picture.clear();
}

bool StartPage::exists() const
{
    return !html().isEmpty();
}

QByteArray StartPage::html() const
{
    const QMutexLocker lock(&m_mutex);
    return m_saved.isEmpty() ? m_usual : m_saved;
}

std::optional<StartPage::File> StartPage::fileAt(const QUrl &address, Asker asker) const
{
    if (asker == Asker::Other || !isNear(address) || address.host() != host)
        return std::nullopt;
    const QString name = address.path().mid(1);
    if (asker == Asker::View) {
        const QByteArray page = html();
        // The mark in front says that it is UTF-8, whatever somebody writes in the page.
        return name.isEmpty() && !page.isEmpty()
                ? std::optional(File{"\xef\xbb\xbf" + page, "text/html"})
                : std::nullopt;
    }
    if (name == "picture.png"_L1) {
        const QMutexLocker lock(&m_mutex);
        return m_picture.isEmpty() ? std::nullopt : std::optional(File{m_picture, "image/png"});
    }
    const QByteArray font = localFont(name);
    return font.isEmpty() ? std::nullopt : std::optional(File{font, "font/ttf"});
}

} // namespace wakaba
