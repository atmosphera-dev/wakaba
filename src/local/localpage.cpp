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

QString encoded(const QString &name)
{
    return QString::fromLatin1(resource(name).toBase64());
}

const QString &style()
{
    static const QString filled =
            filledTemplate(QString::fromUtf8(resource(u"pages/style.css"_s)),
                           {
                                   {u"sans"_s, encoded(u"fonts/WakabaSans.ttf"_s)},
                                   {u"serif"_s, encoded(u"fonts/WakabaSerif.ttf"_s)},
                                   {u"mono"_s, encoded(u"fonts/WakabaMono.ttf"_s)},
                                   {u"mark"_s, encoded(u"wakaba_mark.svg"_s)},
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
    case LocalPage::Damaged:
        return u"damaged"_s;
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
    return u"<a class=\"back\" href=\"%1\"><svg viewBox=\"0 0 20 20\" aria-hidden=\"true\">"
           "<path d=\"M17 10H3M9 4l-6 6 6 6\"/></svg>Go back</a>"_s.arg(
                   linkTarget(address).toHtmlEscaped());
}

QString sentence(const QString &words, const QString &profile)
{
    return words.toHtmlEscaped().replace(u"%1"_s, u"<b>%1</b>"_s.arg(profile.toHtmlEscaped()));
}

// One link, so that it is one stop for the keyboard and one name for a screen reader.
QString choice(const LocalPagePlace &place)
{
    // The lock of ProfileLock.qml.
    static const QString lock =
            u"<span class=\"lock\"><svg viewBox=\"0 0 22 26\" aria-hidden=\"true\"><path d=\""
            "M5 11V8a6 6 0 0 1 12 0v3Q20 11 20 14V21Q20 24 17 24H5Q2 24 2 21V14Q2 11 5 11Z"
            "M8 11V8a3 3 0 0 1 6 0v3ZM10 18a2.2 2.2 0 1 1 2 0v2a1 1 0 0 1 -2 0Z\"/></svg>"
            "Locked</span>"_s;
    const QString picture = place.picture.scheme() == u"data"_s
            ? u"<img alt=\"\" src=\"%1\">"_s.arg(
                      place.picture.toString(QUrl::FullyEncoded).toHtmlEscaped())
            : QString();
    // Not with arg(): a name can look like a place for the next value.
    return filledTemplate(u"<a{{class}} href=\"{{link}}\">{{picture}}<span>{{name}}</span> "
                          "{{lock}}</a>\n"_s,
                          {
                                  {u"class"_s, place.locked ? u" class=\"locked\""_s : QString()},
                                  {u"link"_s, linkTarget(place.link).toHtmlEscaped()},
                                  {u"picture"_s, picture},
                                  {u"name"_s, place.name.toHtmlEscaped()},
                                  {u"lock"_s, place.locked ? lock : QString()},
                          });
}

QString choices(const QList<LocalPagePlace> &places)
{
    if (places.isEmpty())
        return {};
    QString list;
    for (const LocalPagePlace &place : places)
        list += choice(place);
    return u"<h2>Open in another profile</h2>\n<nav>\n"_s + list + u"</nav>"_s;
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
                                  {u"reason"_s, sentence(details.reason, details.profile)},
                                  {u"back"_s, wayBack(details.back)},
                                  {u"places"_s, choices(details.places)},
                          });
}

QString startPage(const QString &handle)
{
    // Without the comment in front, which is about the program.
    static const QString page = [] {
        const QString all = QString::fromUtf8(resource(u"pages/start.html"_s));
        return all.sliced(all.indexOf("<!doctype"_L1));
    }();
    return filledTemplate(page, {{u"handle"_s, handle.toHtmlEscaped()}});
}

QByteArray localFont(const QString &name)
{
    static const QStringList fonts{u"WakabaMono.ttf"_s, u"WakabaSans.ttf"_s, u"WakabaSerif.ttf"_s};
    return fonts.contains(name) ? resource(u"fonts/"_s + name) : QByteArray();
}

QString localPageTitle(LocalPage page, const LocalPageDetails &details)
{
    static const QRegularExpression title(u"<title>(.*)</title>"_s);
    return filledTemplate(title.match(pageTemplate(page)).captured(1),
                          {{u"host"_s, details.address.host()}});
}

} // namespace wakaba
