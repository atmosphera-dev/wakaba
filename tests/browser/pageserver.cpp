// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pageserver.h"

#include <QBuffer>
#include <QFile>
#include <QImage>
#include <QTcpSocket>

using namespace Qt::StringLiterals;

PageServer::PageServer()
{
    if (!listen(QHostAddress::LocalHost))
        qFatal("The page server can't listen");
    connect(this, &QTcpServer::newConnection, this, [this] {
        while (QTcpSocket *socket = nextPendingConnection()) {
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] { answer(socket); });
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        }
    });
}

QUrl PageServer::address(const QString &page) const
{
    return QUrl(QStringLiteral("http://127.0.0.1:%1/%2").arg(serverPort()).arg(page));
}

QStringList PageServer::said() const
{
    return m_said;
}

QStringList PageServer::requests() const
{
    return m_requests;
}

QStringList PageServer::referrers() const
{
    return m_referrers;
}

void PageServer::clear()
{
    m_said.clear();
    m_requests.clear();
    m_referrers.clear();
}

void PageServer::answer(QTcpSocket *socket)
{
    // It speaks no TLS, whose first byte is this one. Real servers hang up as well.
    if (socket->peek(1) == "\x16") {
        socket->abort();
        return;
    }
    // Requests of these pages are small and have no body.
    if (!socket->peek(socket->bytesAvailable()).contains("\r\n\r\n"))
        return;
    const QList<QByteArray> lines = socket->readAll().split('\n');
    const QUrl target = QUrl::fromEncoded(lines.front().split(' ').value(1));

    QByteArray cookies;
    QByteArray referrer;
    for (const QByteArray &line : lines) {
        if (line.toLower().startsWith("cookie:"))
            cookies = line.mid(7).trimmed();
        if (line.toLower().startsWith("referer:"))
            referrer = line.mid(8).trimmed();
    }

    QByteArray headers = "Connection: close\r\nCache-Control: max-age=3600\r\n";
    QByteArray body;
    QByteArray status = "200 OK";
    if (target.path() == u"/say") {
        m_said << QUrl::fromPercentEncoding(target.query(QUrl::FullyEncoded).toLatin1());
    } else {
        m_requests << target.path() + u' ' + QString::fromLatin1(cookies);
        m_referrers << QString::fromLatin1(referrer);
        // The fonts of the look also serve the pages that show it.
        const bool isFont = target.path().startsWith(u"/fonts/");
        // A site has a page at its bare name, too.
        const QString path = target.path() == u"/" ? u"/volcano.html"_s : target.path();
        QFile file((isFont ? u":/qt/qml/Wakaba/Ui"_s : u":/pages"_s) + path);
        if (target.path() == u"/picture.png") {
            headers += "Content-Type: image/png\r\n";
            QImage picture(60, 40, QImage::Format_RGB32);
            picture.fill(QColor(0xc0, 0x10, 0x20));
            QBuffer buffer(&body);
            picture.save(&buffer, "PNG");
        } else if (target.path() == u"/download") {
            headers += "Content-Disposition: attachment; filename=download.bin\r\n";
            body = "data";
        } else if (target.path() == u"/circle") {
            status = "302 Found";
            headers += "Location: /circle\r\n";
        } else if (file.open(QIODevice::ReadOnly)) {
            const QByteArray type = isFont            ? "font/ttf"
                    : target.path().endsWith(u".css") ? "text/css"
                                                      : "text/html";
            headers += "Content-Type: " + type + "\r\nSet-Cookie: fromserver=1; Path=/\r\n";
            if (target.path() == u"/strict.html")
                headers += "Content-Security-Policy: default-src 'self'\r\n";
            body = file.readAll();
        } else {
            status = "404 Not Found";
        }
    }
    socket->write("HTTP/1.1 " + status + "\r\n" + headers
                  + "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
    socket->disconnectFromHost();
}
