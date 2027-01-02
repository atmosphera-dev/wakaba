// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QMutex>
#include <QString>
#include <QUrl>

#include "include/cef_scheme.h"

#include <optional>

namespace wakaba {

// The page that a new tab begins with, in the pages of one context. It is ordinary HTML at an
// address of its own, with a picture and fonts beside it. The user interface sets it, and Alloy's
// IO thread asks. Without a profile there is none.
//
// No site can show it, lead to it or read it. Views go there only when Wakaba wants it, and nobody
// but the page itself gets an answer for the files beside it.
class StartPage
{
public:
    struct File
    {
        QByteArray data;
        const char *type = "";
    };

    static QUrl address();
    // Whether this is the page, or something beside it.
    static bool isNear(const QUrl &address);
    // To be called in every process when Alloy asks for them.
    static void registerScheme(CefRawPtr<CefSchemeRegistrar> registrar);

    // What the page is as long as nobody has saved another one, and the picture in both of them.
    // False when nothing is different.
    bool setUsual(const QByteArray &html, const QByteArray &picture);
    // What was saved. Empty for nothing.
    bool setSaved(const QByteArray &html);
    void clear();

    bool exists() const;
    QByteArray html() const;
    enum class Asker {
        // A view that goes there.
        View,
        // The page itself, for what it needs.
        Page,
        // Anybody else, or the page in a frame.
        Other,
    };
    // What is at this address for whoever asks.
    std::optional<File> fileAt(const QUrl &address, Asker asker) const;

private:
    mutable QMutex m_mutex;
    QByteArray m_usual;
    QByteArray m_saved;
    QByteArray m_picture;
};

} // namespace wakaba
