// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pageinspector.h"

#include "coordinates.h"
#include "domnodes.h"
#include "pointing.h"

#include <QFile>
#include <QJsonArray>
#include <QPointer>

#include <chrono>
#include <memory>
#include <utility>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

const QString WorldName = u"wakaba"_s;
const QString BindingName = u"wakabaReport"_s;

// DevTools can't put a deeper page into one message.
constexpr int StepDepth = 50;

// Pages get the time of an event rounded, by less than this many milliseconds.
constexpr double PageClockRounding = 0.5;

// The script is a function of the time that settles what the mouse is on.
QString watcherScript()
{
    QFile file(u":/wakaba/page/pagewatcher.js"_s);
    const bool opened = file.open(QIODevice::ReadOnly);
    Q_ASSERT(opened);
    if (!opened)
        return {};
    return u'(' + QString::fromUtf8(file.readAll()) + u")("_s
            + QString::number(pointing::settleAfter.count()) + u");"_s;
}

} // namespace

PageInspector::PageInspector(ProtocolTransport *transport, QObject *parent)
    : QObject(parent), m_client(transport)
{
    connect(&m_client, &ProtocolClient::eventReceived, this, &PageInspector::onEvent);
}

void PageInspector::start()
{
    // Line breaks between elements count too: a <pre> is wrong without them.
    setUp(u"DOM.enable"_s, {{u"includeWhitespace"_s, u"all"_s}});
    // The answer waits for the page's style sheets, so nothing else waits for it.
    setUp(u"CSS.enable"_s, {}, [this] {
        m_stylesReady = true;
        emit stylesReadyChanged();
    });
    setUp(u"Page.enable"_s);
    // Without this the reports of the private script don't arrive.
    setUp(u"Runtime.enable"_s);
    setUp(u"Runtime.addBinding"_s,
          {{u"name"_s, BindingName}, {u"executionContextName"_s, WorldName}});
    // For readClock(). Before the script, whose first report leads there.
    setUp(u"Performance.enable"_s);
    setUp(u"Page.addScriptToEvaluateOnNewDocument"_s,
          {{u"source"_s, watcherScript()},
           {u"worldName"_s, WorldName},
           {u"runImmediately"_s, true}});
    readDocument();
}

void PageInspector::pointAt(int nodeId)
{
    m_chosenAt = pageTime();
    // The page needn't hear that the user works with the element it points at anyway, for
    // example at each step of a drag. If it wasn't there yet, its next report shows it.
    const bool isPointedAt = nodeId == m_nodeId && m_nodeId != 0 && !m_choiceUnderWay
            && m_identified == m_report.element;
    if (!isPointedAt || !m_chosenAt)
        tellChoice(nodeId);
}

void PageInspector::tellChoice(int nodeId)
{
    m_choiceUnderWay = m_chosenAt.has_value();
    callInPage(nodeId, u"function(chosenAt) { wakaba.watch(this, chosenAt); }"_s,
               {QJsonObject{{u"value"_s, m_chosenAt ? QJsonValue(*m_chosenAt) : QJsonValue()}}},
               [this, chosenAt = m_chosenAt] {
                   if (chosenAt == m_chosenAt)
                       giveUpChoice();
               });
}

// The page has no such node any more, so what it points at counts again.
void PageInspector::giveUpChoice()
{
    m_chosenAt.reset();
    m_choiceUnderWay = false;
    onReport(PageReport(m_lastReport));
    identifyPointedElement();
}

void PageInspector::setMouseEnabled(bool enabled)
{
    if (std::exchange(m_mouseEnabled, enabled) == enabled)
        return;
    m_mouseSince = pageTime();
    if (!enabled)
        passBy();
}

bool PageInspector::acceptsMouse(const PageReport &report) const
{
    return !report.byMouse
            || (m_mouseEnabled && (!m_mouseSince || report.pointedAt >= *m_mouseSince));
}

void PageInspector::passBy()
{
    if (m_world == 0)
        return;
    const auto now = pageTime();
    const QString time = now ? QString::number(*now, 'f', 3) : QString();
    m_client.send(u"Runtime.evaluate"_s,
                  {{u"expression"_s, u"wakaba.passBy(%1)"_s.arg(time)},
                   {u"contextId"_s, m_world},
                   {u"silent"_s, true}});
}

void PageInspector::scrollTo(int nodeId)
{
    m_client.send(u"DOM.scrollIntoViewIfNeeded"_s, {{u"nodeId"_s, nodeId}});
}

void PageInspector::setEntered(int nodeId, bool entered)
{
    callInPage(nodeId, u"function(entered) { wakaba.setEntered(this, entered); }"_s,
               {QJsonObject{{u"value"_s, entered}}});
}

void PageInspector::middleOfView(const QObject *context,
                                 std::function<void(int nodeId, double partAbove)> callback)
{
    m_client.request(
            u"Runtime.evaluate"_s,
            {{u"expression"_s, u"wakaba.middle()"_s},
             {u"contextId"_s, m_world},
             {u"silent"_s, true}},
            context, [this, context, callback = std::move(callback)](const ProtocolReply &reply) {
                const QString objectId = reply.result["result"_L1]["objectId"_L1].toString();
                if (objectId.isEmpty()) {
                    callback(0, 0);
                    return;
                }
                const auto part = std::make_shared<double>(0);
                m_client.request(u"Runtime.callFunctionOn"_s,
                                 {{u"objectId"_s, objectId},
                                  {u"functionDeclaration"_s,
                                   u"function() { return wakaba.partAboveMiddle(this); }"_s},
                                  {u"returnByValue"_s, true},
                                  {u"silent"_s, true}},
                                 context, [part](const ProtocolReply &reply) {
                                     *part = reply.result["result"_L1]["value"_L1].toDouble();
                                 });
                // Answers come in the order of the requests.
                m_client.request(u"DOM.requestNode"_s, {{u"objectId"_s, objectId}}, context,
                                 [part, callback](const ProtocolReply &reply) {
                                     callback(reply.result.value("nodeId"_L1).toInt(), *part);
                                 });
                release(objectId);
            });
}

void PageInspector::elementAt(QPointF view, const QObject *context,
                              std::function<void(int nodeId)> callback)
{
    const QPointF place = view / m_zoom;
    m_client.request(
            u"Runtime.evaluate"_s,
            {{u"expression"_s, u"wakaba.at(%1, %2)"_s.arg(place.x()).arg(place.y())},
             {u"contextId"_s, m_world},
             {u"silent"_s, true}},
            context, [this, context, callback = std::move(callback)](const ProtocolReply &reply) {
                const QString objectId = reply.result["result"_L1]["objectId"_L1].toString();
                if (objectId.isEmpty()) {
                    callback(0);
                    return;
                }
                m_client.request(u"DOM.requestNode"_s, {{u"objectId"_s, objectId}}, context,
                                 [callback](const ProtocolReply &reply) {
                                     callback(reply.result.value("nodeId"_L1).toInt());
                                 });
                release(objectId);
            });
}

void PageInspector::nodeAt(QPointF view, const QObject *context,
                           std::function<void(int nodeId)> callback)
{
    const QPoint point = documentPoint(view, m_zoom, scroll());
    m_client.request(u"DOM.getNodeForLocation"_s, {{u"x"_s, point.x()}, {u"y"_s, point.y()}},
                     context, [callback = std::move(callback)](const ProtocolReply &reply) {
                         callback(reply.result.value("nodeId"_L1).toInt());
                     });
}

void PageInspector::boxOf(int nodeId, const QObject *context,
                          std::function<void(QRectF view)> callback)
{
    m_client.request(u"DOM.getBoxModel"_s, {{u"nodeId"_s, nodeId}}, context,
                     [this, callback = std::move(callback)](const ProtocolReply &reply) {
                         const QJsonArray quad = reply.result["model"_L1]["border"_L1].toArray();
                         callback(viewRect(boundsOfQuad(quad), m_zoom));
                     });
}

void PageInspector::computedStyles(int nodeId, const QObject *context,
                                   std::function<void(const std::optional<Styles> &)> callback)
{
    m_client.request(u"CSS.getComputedStyleForNode"_s, {{u"nodeId"_s, nodeId}}, context,
                     [callback = std::move(callback)](const ProtocolReply &reply) {
                         if (!reply.ok()) {
                             callback(std::nullopt);
                             return;
                         }
                         Styles styles;
                         const QJsonArray list = reply.result.value("computedStyle"_L1).toArray();
                         styles.reserve(list.size());
                         for (const QJsonValue &style : list) {
                             styles.insert(style["name"_L1].toString(),
                                           style["value"_L1].toString());
                         }
                         callback(styles);
                     });
}

void PageInspector::automaticProperties(
        int nodeId, const QStringList &properties, const QObject *context,
        std::function<void(const std::optional<QStringList> &)> callback)
{
    privateObject(nodeId, context, [=, this](const QString &objectId, auto) {
        if (objectId.isEmpty()) {
            callback(std::nullopt);
            return;
        }
        const QJsonObject names{{u"value"_s, QJsonArray::fromStringList(properties)}};
        m_client.request(
                u"Runtime.callFunctionOn"_s,
                {{u"objectId"_s, objectId},
                 {u"functionDeclaration"_s,
                  u"function(names) { const styles ="
                  " Element.prototype.computedStyleMap.call(this);"
                  " return names.filter(name => String(styles.get(name)) === 'auto'); }"_s},
                 {u"arguments"_s, QJsonArray{names}},
                 {u"returnByValue"_s, true},
                 {u"silent"_s, true}},
                context, [callback](const ProtocolReply &reply) {
                    const QJsonValue value = reply.result["result"_L1]["value"_L1];
                    if (!value.isArray()) {
                        callback(std::nullopt);
                        return;
                    }
                    QStringList automatic;
                    for (const QJsonValue &name : value.toArray())
                        automatic.append(name.toString());
                    callback(automatic);
                });
        release(objectId);
    });
}

void PageInspector::setText(int nodeId, const QString &text, const QObject *context,
                            std::function<void(bool ok)> callback)
{
    m_client.request(
            u"DOM.setNodeValue"_s, {{u"nodeId"_s, nodeId}, {u"value"_s, text}}, context,
            [callback = std::move(callback)](const ProtocolReply &reply) { callback(reply.ok()); });
}

void PageInspector::setAttribute(int nodeId, const QString &name, const QString &value,
                                 const QObject *context, std::function<void(bool ok)> callback)
{
    m_client.request(
            u"DOM.setAttributeValue"_s,
            {{u"nodeId"_s, nodeId}, {u"name"_s, name}, {u"value"_s, value}}, context,
            [callback = std::move(callback)](const ProtocolReply &reply) { callback(reply.ok()); });
}

void PageInspector::checkStyle(int nodeId, const QString &property, const QString &value,
                               const QObject *context,
                               std::function<void(bool isKnown, bool fits)> callback)
{
    privateObject(nodeId, context, [=, this](const QString &objectId, auto) {
        if (objectId.isEmpty()) {
            callback(true, true);
            return;
        }
        m_client.request(u"Runtime.callFunctionOn"_s,
                         {{u"objectId"_s, objectId},
                          {u"functionDeclaration"_s,
                           u"function(property, value) { return ['inherit', value].map("
                           "(value) => CSS.supports(property, value)); }"_s},
                          {u"arguments"_s,
                           QJsonArray{QJsonObject{{u"value"_s, property}},
                                      QJsonObject{{u"value"_s, value}}}},
                          {u"returnByValue"_s, true},
                          {u"silent"_s, true}},
                         context, [callback](const ProtocolReply &reply) {
                             const QJsonValue answer = reply.result["result"_L1]["value"_L1];
                             callback(answer[0].toBool(true), answer[1].toBool(true));
                         });
        release(objectId);
    });
}

void PageInspector::isAddress(int nodeId, const QString &text, const QObject *context,
                              std::function<void(bool)> callback)
{
    privateObject(nodeId, context, [=, this](const QString &objectId, auto) {
        if (objectId.isEmpty()) {
            callback(true);
            return;
        }
        m_client.request(u"Runtime.callFunctionOn"_s,
                         {{u"objectId"_s, objectId},
                          {u"functionDeclaration"_s,
                           u"function(text) { return URL.canParse(text, this.baseURI); }"_s},
                          {u"arguments"_s, QJsonArray{QJsonObject{{u"value"_s, text}}}},
                          {u"returnByValue"_s, true},
                          {u"silent"_s, true}},
                         context, [callback](const ProtocolReply &reply) {
                             callback(reply.result["result"_L1]["value"_L1].toBool(true));
                         });
        release(objectId);
    });
}

void PageInspector::setUp(const QString &method, const QJsonObject &params,
                          std::function<void()> done)
{
    m_client.request(
            method, params, this,
            [this, method, done = std::move(done)](const ProtocolReply &reply) {
                if (!reply.ok())
                    emit setupFailed(method);
                else if (done)
                    done();
            },
            ProtocolClient::Lifetime::Connection);
}

void PageInspector::onEvent(const QString &method, const QJsonObject &params)
{
    if (method == "Runtime.bindingCalled"_L1) {
        if (params.value("name"_L1).toString() != BindingName)
            return;
        const auto report = parsePageReport(params.value("payload"_L1).toString());
        if (!report)
            return;
        const int world = params.value("executionContextId"_L1).toInt();
        if (std::exchange(m_world, world) != world)
            readClock();
        onReport(*report);
        for (const Call &call : std::exchange(m_waitingCalls, {}))
            callInPage(call.nodeId, call.function, call.arguments, call.nodeGone);
    } else if (method == "Runtime.executionContextsCleared"_L1
               || method == "Inspector.targetCrashed"_L1) {
        leavePage();
    } else if (method == "DOM.documentUpdated"_L1) {
        expireIds();
        emit domEvent(method, params);
        readDocument();
    } else if (method.startsWith("DOM."_L1)) {
        emit domEvent(method, params);
        for (const int nodeId : nodesWithMissingChildren(method, params))
            requestChildren(nodeId);
    }
}

void PageInspector::onReport(const PageReport &newReport)
{
    m_lastReport = newReport;
    PageReport report = newReport;
    const PageReport before = m_report;
    if (!acceptsMouse(report)) {
        report.element = before.element;
        report.byMouse = before.byMouse;
        report.pointedAt = before.pointedAt;
        report.box = before.box;
        report.seen = before.seen;
    }
    if (!m_chosenAt || report.pointedAt >= *m_chosenAt) {
        m_choiceUnderWay = false;
    } else if (report.element != before.element) {
        // From before the choice. The rest of the report is as good as any.
        report.element = before.element;
        report.byMouse = before.byMouse;
        report.pointedAt = before.pointedAt;
        report.box = before.box;
        report.seen = before.seen;
        if (!m_choiceUnderWay)
            tellChoice(m_nodeId);
    }
    m_report = report;
    if (report.pixelRatio != before.pixelRatio)
        readZoom();
    updateBox();
    if (report.scroll != before.scroll || report.viewSize != before.viewSize
        || report.pageSize != before.pageSize) {
        emit viewChanged();
    }
    if (report.seen != before.seen)
        emit seenChanged();
    if (report.background != before.background)
        emit backgroundChanged();
    // The same element again, but at another time: maybe another node was chosen meanwhile.
    if (report.element != before.element || report.pointedAt != before.pointedAt)
        identifyPointedElement();
}

void PageInspector::leavePage()
{
    m_client.dropPageRequests();
    m_waitingCalls.clear();
    m_world = 0;
    m_documentRead = false;
    m_report.element = 0;
    m_report.pointedAt = 0;
    m_clockStart.reset();
    m_mouseSince.reset();
    m_chosenAt.reset();
    m_choiceUnderWay = false;
    updateBox();
    setNodeId(0);
    emit pageLeft();
}

void PageInspector::expireIds()
{
    m_client.dropPageRequests();
    m_waitingCalls.clear();
    m_documentRead = false;
    if (m_choiceUnderWay) {
        // It may never get there. What was pointed at before doesn't come back.
        m_report.element = 0;
        updateBox();
    }
    setNodeId(0);
    // The page stays, but everything around it starts again.
    if (m_world != 0) {
        if (!m_clockStart)
            readClock();
        m_client.send(u"Runtime.evaluate"_s,
                      {{u"expression"_s, u"wakaba.leaveAll()"_s}, {u"contextId"_s, m_world}});
    }
    emit idsExpired();
}

void PageInspector::requestDocument()
{
    if (m_documentRead)
        expireIds();
    readDocument();
}

void PageInspector::readDocument()
{
    if (m_documentUnderWay)
        return;
    m_documentUnderWay = true;
    readZoom();
    m_client.request(u"DOM.getDocument"_s, {{u"depth"_s, -1}, {u"pierce"_s, true}}, this,
                     [this](const ProtocolReply &reply) {
                         if (reply.outcome == ProtocolReply::Outcome::Refused) {
                             readDocumentInSteps();
                             return;
                         }
                         m_documentUnderWay = false;
                         if (!reply.ok())
                             return;
                         m_documentRead = true;
                         emit documentRead(reply.result);
                         identifyPointedElement();
                     });
}

void PageInspector::readDocumentInSteps()
{
    m_client.request(u"DOM.getDocument"_s, {{u"depth"_s, StepDepth}, {u"pierce"_s, true}}, this,
                     [this](const ProtocolReply &reply) {
                         m_documentUnderWay = false;
                         if (!reply.ok())
                             return;
                         m_documentRead = true;
                         emit documentRead(reply.result);
                         const QJsonObject root = reply.result.value("root"_L1).toObject();
                         for (const int nodeId : nodesWithMissingChildren(root))
                             requestChildren(nodeId);
                         identifyPointedElement();
                     });
}

void PageInspector::readZoom()
{
    m_client.request(u"Page.getLayoutMetrics"_s, {}, this, [this](const ProtocolReply &reply) {
        const double zoom = reply.result["cssVisualViewport"_L1]["zoom"_L1].toDouble(1);
        if (!reply.ok() || zoom <= 0 || zoom == m_zoom)
            return;
        m_zoom = zoom;
        emit viewChanged();
        updateBox();
    });
}

// The engine stamps mouse events with the ticks that std::chrono::steady_clock has too. A page
// only counts them from another moment.
//
// The browser lets this question overtake all others. So it is only asked when the page has
// said something, or the answer could be about the page before it.
void PageInspector::readClock()
{
    m_client.request(u"Performance.getMetrics"_s, {}, this, [this](const ProtocolReply &reply) {
        for (const QJsonValue &metric : reply.result.value("metrics"_L1).toArray()) {
            if (metric["name"_L1] == "NavigationStart"_L1)
                m_clockStart = metric["value"_L1].toDouble() * 1000;
        }
    });
}

std::optional<double> PageInspector::pageTime() const
{
    if (!m_clockStart)
        return std::nullopt;
    const std::chrono::duration<double, std::milli> now =
            std::chrono::steady_clock::now().time_since_epoch();
    return now.count() - *m_clockStart + PageClockRounding;
}

void PageInspector::requestChildren(int nodeId)
{
    if (m_childrenUnderWay.contains(nodeId))
        return;
    m_childrenUnderWay.insert(nodeId);
    // Not all levels at once: see StepDepth. The next step follows from the event.
    m_client.request(u"DOM.requestChildNodes"_s,
                     {{u"nodeId"_s, nodeId}, {u"depth"_s, StepDepth}, {u"pierce"_s, true}}, this,
                     [this, nodeId](const ProtocolReply &) { m_childrenUnderWay.remove(nodeId); });
}

void PageInspector::requestAttributes(const QList<int> &nodeIds)
{
    for (const int nodeId : nodeIds) {
        if (const auto it = m_attributesUnderWay.find(nodeId); it != m_attributesUnderWay.end())
            *it = true;
        else
            readAttributes(nodeId);
    }
}

void PageInspector::readAttributes(int nodeId)
{
    m_attributesUnderWay.insert(nodeId, false);
    m_client.request(u"DOM.getAttributes"_s, {{u"nodeId"_s, nodeId}}, this,
                     [this, nodeId](const ProtocolReply &reply) {
                         const bool again = m_attributesUnderWay.take(nodeId);
                         if (!reply.ok())
                             return;
                          emit attributesRead(nodeId, reply.result);
                          if (again)
                              readAttributes(nodeId);
                     });
}

void PageInspector::identifyPointedElement()
{
    // The page is about to say what was chosen.
    if (m_choiceUnderWay)
        return;
    const int element = m_report.element;
    if (element == 0) {
        setNodeId(0);
        return;
    }
    // Ids exist only once the document was read; it is asked again then.
    if (!m_documentRead)
        return;

    m_client.request(u"Runtime.evaluate"_s,
                     {{u"expression"_s, u"wakaba.element(%1)"_s.arg(element)},
                      {u"contextId"_s, m_world},
                      {u"silent"_s, true}},
                     this, [this, element](const ProtocolReply &reply) {
                         const QString objectId =
                                 reply.result["result"_L1]["objectId"_L1].toString();
                         // No object: the mouse is already somewhere else, and a report about it follows.
                         if (objectId.isEmpty())
                             return;
                         m_client.request(u"DOM.requestNode"_s, {{u"objectId"_s, objectId}}, this,
                                          [this, element](const ProtocolReply &reply) {
                                              if (element != m_report.element || m_choiceUnderWay
                                                  || !acceptsMouse(m_report))
                                                  return;
                                              m_identified = element;
                                              setNodeId(reply.result.value("nodeId"_L1).toInt());
                                          });
                         release(objectId);
                     });
}

void PageInspector::setNodeId(int nodeId)
{
    if (std::exchange(m_nodeId, nodeId) != nodeId)
        emit nodeIdChanged();
    emit nodeIdentified();
}

void PageInspector::updateBox()
{
    const QRectF box = m_report.element ? viewRect(m_report.box, m_zoom) : QRectF();
    if (box == m_box)
        return;
    m_box = box;
    emit boxChanged();
}

// Calls a function of the private world with the node as this.
void PageInspector::callInPage(int nodeId, const QString &function, const QJsonArray &arguments,
                               const std::function<void()> &nodeGone)
{
    // The source can be there, and be used, before the page was drawn once.
    if (m_world == 0) {
        m_waitingCalls.append({nodeId, function, arguments, nodeGone});
        return;
    }
    privateObject(nodeId, this, [=, this](const QString &objectId, ProtocolReply::Outcome outcome) {
        if (outcome == ProtocolReply::Outcome::Refused && nodeGone)
            nodeGone();
        if (objectId.isEmpty())
            return;
        m_client.send(u"Runtime.callFunctionOn"_s,
                      {{u"objectId"_s, objectId},
                       {u"functionDeclaration"_s, function},
                       {u"arguments"_s, arguments},
                       {u"silent"_s, true}});
        release(objectId);
    });
}

// The node as an object of the private world, where the page can't have changed anything.
void PageInspector::privateObject(int nodeId, const QObject *context, ObjectCallback callback)
{
    if (m_world == 0) {
        callback({}, ProtocolReply::Outcome::PageGone);
        return;
    }
    m_client.request(
            u"DOM.resolveNode"_s, {{u"nodeId"_s, nodeId}, {u"executionContextId"_s, m_world}},
            context, [callback = std::move(callback)](const ProtocolReply &reply) {
                callback(reply.result["object"_L1]["objectId"_L1].toString(), reply.outcome);
            });
}

void PageInspector::release(const QString &objectId)
{
    m_client.send(u"Runtime.releaseObject"_s, {{u"objectId"_s, objectId}});
}

void PageInspector::removeEmptyStyle(int nodeId, const QObject *context,
                                     std::function<void(bool)> callback)
{
    privateObject(nodeId, context,
                  [this, context, callback = std::move(callback)](
                          const QString &objectId, ProtocolReply::Outcome) {
        if (objectId.isEmpty()) {
            callback(false);
            return;
        }
        const QPointer<PageInspector> alive(this);
        m_client.request(
                u"Runtime.callFunctionOn"_s,
                {{u"objectId"_s, objectId},
                 {u"functionDeclaration"_s,
                  u"function() {"
                  " if (Element.prototype.getAttribute.call(this, 'style') !== '') return false;"
                  " Element.prototype.removeAttribute.call(this, 'style'); return true; }"_s},
                 {u"silent"_s, true}, {u"returnByValue"_s, true}},
                context, [callback](const ProtocolReply &reply) {
                    callback(reply.ok() && reply.result["result"_L1]["value"_L1].toBool());
                });
        if (alive)
            release(objectId);
    });
}

} // namespace wakaba
