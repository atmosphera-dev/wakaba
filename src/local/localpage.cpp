// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "localpage.h"

#include <QFile>
#include <QRegularExpression>

using namespace Qt::StringLiterals;

namespace wakaba {

namespace {

QByteArray resource(const QString &name)
{
    QFile file(u":/wakaba/local/"_s + name);
    if (!file.open(QIODevice::ReadOnly))
        qFatal("Missing in the program: %ls", qUtf16Printable(name));
    return file.readAll();
}

QString font(const QString &name)
{
    return QString::fromLatin1(resource(u"fonts/%1.ttf"_s.arg(name)).toBase64());
}

const QString &style()
{
    static const QString filled = filledTemplate(QString::fromUtf8(resource(u"pages/style.css"_s)),
                                                 {
                                                         {u"sans"_s, font(u"WakabaSans"_s)},
                                                         {u"serif"_s, font(u"WakabaSerif"_s)},
                                                         {u"mono"_s, font(u"WakabaMono"_s)},
                                                 });
    return filled;
}

QString fileName(LocalPage page)
{
    switch (page) {
    case LocalPage::NotAnAddress:
        return u"not-an-address"_s;
    case LocalPage::NoSuchPlace:
        return u"no-such-place"_s;
    case LocalPage::NoAnswer:
        return u"no-answer"_s;
    case LocalPage::NotSafe:
        return u"not-safe"_s;
    case LocalPage::Blocked:
        return u"blocked"_s;
    case LocalPage::Stopped:
        return u"stopped"_s;
    }
    Q_UNREACHABLE_RETURN({});
}

QString pageTemplate(LocalPage page)
{
    return QString::fromUtf8(resource(u"pages/%1.html"_s.arg(fileName(page))));
}

QString wayBack(const QUrl &address)
{
    if (address.isEmpty())
        return {};
    return u"<a href=\"%1\">Go back</a>"_s.arg(linkTarget(address).toHtmlEscaped());
}

} // namespace

QString filledTemplate(const QString &text, const QHash<QString, QString> &values)
{
    static const QRegularExpression place(u"\\{\\{(\\w+)\\}\\}"_s);
    QString filled;
    qsizetype done = 0;
    for (const QRegularExpressionMatch &match : place.globalMatch(text)) {
        filled += QStringView(text).mid(done, match.capturedStart() - done);
        filled += values.value(match.captured(1));
        done = match.capturedEnd();
    }
    filled += QStringView(text).mid(done);
    return filled;
}

QString linkTarget(const QUrl &address)
{
    const bool isSite = address.scheme() == u"http"_s || address.scheme() == u"https"_s;
    return isSite ? address.toString(QUrl::FullyEncoded) : QString();
}

QString localPage(LocalPage page, const LocalPageDetails &details)
{
    return filledTemplate(pageTemplate(page),
                          {
                                  {u"style"_s, style()},
                                  {u"host"_s, details.address.host().toHtmlEscaped()},
                                  {u"link"_s, linkTarget(details.address).toHtmlEscaped()},
                                  {u"reason"_s, details.reason.toHtmlEscaped()},
                                  {u"back"_s, wayBack(details.back)},
                          });
}

QString localPageTitle(LocalPage page)
{
    static const QRegularExpression title(u"<title>(.*)</title>"_s);
    return title.match(pageTemplate(page)).captured(1);
}

} // namespace wakaba
