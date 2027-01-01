// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QFile>
#include <QProcess>
#include <QSslConfiguration>
#include <QSslKey>
#include <QSslServer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>

#include <memory>

// A server that nobody vouches for.
inline std::unique_ptr<QSslServer> untrustedServer()
{
    using namespace Qt::StringLiterals;
    const QTemporaryDir folder;
    const auto read = [&](const QString &name) {
        QFile file(folder.filePath(name));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    };
    const int result = QProcess::execute(
            u"openssl"_s,
            {u"req"_s, u"-quiet"_s, u"-x509"_s, u"-newkey"_s, u"rsa:2048"_s, u"-nodes"_s,
             u"-subj"_s, u"/CN=127.0.0.1"_s, u"-addext"_s, u"subjectAltName=IP:127.0.0.1"_s,
             u"-days"_s, u"30"_s, u"-keyout"_s, folder.filePath(u"key"_s), u"-out"_s,
             folder.filePath(u"certificate"_s)});
    auto server = std::make_unique<QSslServer>();
    QSslConfiguration configuration = QSslConfiguration::defaultConfiguration();
    configuration.setLocalCertificate(QSslCertificate(read(u"certificate"_s)));
    configuration.setPrivateKey(QSslKey(read(u"key"_s), QSsl::Rsa));
    server->setSslConfiguration(configuration);
    if (result != 0 || !server->listen(QHostAddress::LocalHost))
        qFatal("The server without a good certificate can't start");
    return server;
}

// Passes everything on to another server here, and notes how each visitor begins: with TLS,
// as for https, or with anything else.
class NotingDoor : public QTcpServer
{
public:
    explicit NotingDoor(quint16 behind)
    {
        if (!listen(QHostAddress::LocalHost))
            qFatal("The door can't listen");
        connect(this, &QTcpServer::newConnection, this, [this, behind] {
            while (QTcpSocket *visitor = nextPendingConnection()) {
                auto *server = new QTcpSocket(visitor);
                server->connectToHost(QHostAddress::LocalHost, behind);
                connect(visitor, &QTcpSocket::readyRead, this, [this, visitor, server] {
                    const QByteArray data = visitor->readAll();
                    if (!visitor->property("known").toBool()) {
                        visitor->setProperty("known", true);
                        ++(data.startsWith('\x16') ? secure : plain);
                    }
                    server->write(data);
                });
                connect(server, &QTcpSocket::readyRead, visitor,
                        [visitor, server] { visitor->write(server->readAll()); });
                connect(server, &QTcpSocket::disconnected, visitor,
                        &QTcpSocket::disconnectFromHost);
                connect(visitor, &QTcpSocket::disconnected, visitor, &QObject::deleteLater);
            }
        });
    }

    int secure = 0;
    int plain = 0;
};
