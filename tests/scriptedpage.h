// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "protocoltransport.h"

#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

// A page that does nothing by itself: requests wait until the test lets them be answered.
class ScriptedPage : public wakaba::ProtocolTransport
{
public:
    struct Request
    {
        int id = 0;
        QString method;
        QJsonObject params;
    };
    // Returns the result, or a text as the reason to refuse.
    struct Answer
    {
        QJsonObject result = {};
        QString refusal = {};
    };
    using Script = std::function<Answer(const QJsonObject &params)>;

    void send(const QByteArray &json) override
    {
        const QJsonObject message = QJsonDocument::fromJson(json).object();
        const Request request{message.value("id").toInt(), message.value("method").toString(),
                              message.value("params").toObject()};
        sent.append(request);
        waiting.append(request);
        if (answersAtOnce)
            answerNext();
    }

    void receiveText(const QByteArray &json) const { receive(json); }
    void event(const QString &method, const QJsonObject &params = {}) const
    {
        receiveJson({{"method", method}, {"params", params}});
    }
    void answer(int id, const Answer &answer) const
    {
        if (answer.refusal.isEmpty())
            receiveJson({{"id", id}, {"result", answer.result}});
        else
            receiveJson({{"id", id},
                         {"error", QJsonObject{{"code", -32000}, {"message", answer.refusal}}}});
    }

    // Answers the oldest request by the script; requests without one get an empty result.
    bool answerNext()
    {
        if (waiting.isEmpty())
            return false;
        const Request request = waiting.takeFirst();
        const Script script = scripts.value(request.method);
        answer(request.id, script ? script(request.params) : Answer());
        return true;
    }
    void answerAll()
    {
        while (answerNext()) { }
    }

    QStringList sentMethods() const
    {
        QStringList methods;
        for (const Request &request : sent)
            methods.append(request.method);
        return methods;
    }
    QList<QJsonObject> sentParams(const QString &method) const
    {
        QList<QJsonObject> params;
        for (const Request &request : sent) {
            if (request.method == method)
                params.append(request.params);
        }
        return params;
    }

    QHash<QString, Script> scripts;
    QList<Request> sent;
    QList<Request> waiting;
    bool answersAtOnce = false;

private:
    void receiveJson(const QJsonObject &message) const
    {
        receive(QJsonDocument(message).toJson(QJsonDocument::Compact));
    }
};
