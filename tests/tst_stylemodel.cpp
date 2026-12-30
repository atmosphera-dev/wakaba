// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "scriptedpage.h"
#include "editsteps.h"
#include "inlinestyle.h"
#include "pageinspector.h"
#include "stylemodel.h"

#include <QAbstractItemModelTester>
#include <QJsonArray>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QRegularExpression>
#include <QTest>

#include <memory>

using namespace wakaba;
using namespace Qt::StringLiterals;

// Elements with a style attribute that works the way it does in the browser:
// tst_realpage shows that the browser does the same.
class StyledPage : public ScriptedPage
{
public:
    struct Element
    {
        QString tag;
        std::optional<QString> style = {};
        QHash<QString, QString> computed = {};
    };

    StyledPage()
    {
        scripts = {
                {u"Runtime.evaluate"_s,
                 [](const QJsonObject &params) {
                     const QString number =
                             params.value("expression"_L1).toString().section(u'(', 1).chopped(1);
                     return Answer{{{u"result"_s, QJsonObject{{u"objectId"_s, number}}}}};
                 }},
                {u"DOM.requestNode"_s,
                 [this](const QJsonObject &params) {
                     const int element = params.value("objectId"_L1).toString().toInt();
                     return Answer{{{u"nodeId"_s, firstNodeId + element}}};
                 }},
                {u"DOM.resolveNode"_s,
                 [](const QJsonObject &params) {
                     return Answer{
                             {{u"object"_s,
                               QJsonObject{{u"objectId"_s,
                                            QString::number(params.value(u"nodeId"_s).toInt())}}}}};
                 }},
                {u"Runtime.callFunctionOn"_s,
                 [this](const QJsonObject &params) {
                     if (params.value(u"functionDeclaration"_s)
                                 .toString()
                                 .contains(u"CSS.supports"))
                         return supports(params["arguments"_L1][0]["value"_L1].toString(),
                                         params["arguments"_L1][1]["value"_L1].toString());
                     if (params.value(u"functionDeclaration"_s)
                                 .toString()
                                 .contains(u"removeAttribute")) {
                         const int id = params.value(u"objectId"_s).toString().toInt();
                         const int number = id - firstNodeId;
                         const bool removed = elements.contains(number)
                                 && elements[number].style == std::optional<QString>(QString());
                         if (removed) {
                             elements[number].style.reset();
                             event(u"DOM.attributeRemoved"_s,
                                   {{u"nodeId"_s, id}, {u"name"_s, u"style"_s}});
                         }
                         return Answer{{{u"result"_s, QJsonObject{{u"value"_s, removed}}}}};
                     }
                     const QJsonArray automatic{u"width"_s};
                     return Answer{{{u"result"_s, QJsonObject{{u"value"_s, automatic}}}}};
                 }},
                {u"DOM.describeNode"_s,
                 [this](const QJsonObject &params) {
                     const int number = numberOf(params);
                     const Element &element = elements[number];
                     QJsonArray attributes{u"class"_s, u"style"_s};
                     if (element.style) {
                         attributes.append(u"style"_s);
                         attributes.append(*element.style);
                     }
                     return Answer{{{u"node"_s,
                                     QJsonObject{{u"localName"_s, element.tag},
                                                 {u"backendNodeId"_s, 1000 + number},
                                                 {u"attributes"_s, attributes}}}}};
                 }},
                {u"CSS.getComputedStyleForNode"_s,
                 [this](const QJsonObject &params) {
                     return Answer{{{u"computedStyle"_s, computed(elements[numberOf(params)])}}};
                 }},
                {u"CSS.getInlineStylesForNode"_s,
                 [this](const QJsonObject &params) {
                     return Answer{{{u"inlineStyle"_s, inlineStyle(numberOf(params))}}};
                 }},
                {u"CSS.setStyleTexts"_s, [this](const QJsonObject &params) { return set(params); }},
                {u"DOM.pushNodesByBackendIdsToFrontend"_s,
                 [this](const QJsonObject &params) {
                     QJsonArray nodeIds;
                     for (const QJsonValue &id : params.value("backendNodeIds"_L1).toArray()) {
                         const int number = id.toInt() - 1000;
                         nodeIds.append(elements.contains(number) ? firstNodeId + number : 0);
                     }
                     return Answer{{{u"nodeIds"_s, nodeIds}}};
                 }},
                {u"DOM.removeAttribute"_s,
                 [this](const QJsonObject &params) {
                     elements[numberOf(params)].style.reset();
                     event(u"DOM.attributeRemoved"_s, params);
                     return Answer();
                 }},
        };
    }

    void point(int element, int width = 9)
    {
        event(u"Runtime.bindingCalled"_s,
              {{u"name"_s, u"wakabaReport"_s},
               {u"executionContextId"_s, 9},
               {u"payload"_s,
                u"{\"element\":%1,\"box\":[0,0,%2,9],\"scroll\":[0,0],\"view\":[8,6],"
                "\"page\":[8,6],\"pixelRatio\":1}"_s.arg(element)
                        .arg(width)}});
    }

    // As the page's own script does it.
    void setStyleByPage(int element, const QString &text)
    {
        elements[element].style = text;
        event(u"DOM.inlineStyleInvalidated"_s, {{u"nodeIds"_s, QJsonArray{firstNodeId + element}}});
    }

    QHash<int, Element> elements;
    int firstNodeId = 100;
    QString refusal;
    // Rules of the page that win over inline styles.
    QHash<QString, QString> important;
    // What some words mean.
    const QHash<QString, QString> words{{u"red"_s, u"rgb(255, 0, 0)"_s},
                                        {u"2em"_s, u"32px"_s},
                                        {u"italic"_s, u"italic"_s},
                                        {u"auto"_s, u"auto"_s}};

private:
    Answer supports(const QString &property, const QString &value) const
    {
        static const QRegularExpression sizes(u"^(-?[0-9.]+px ?)+$|^#[0-9a-f]{6}$"_s);
        const QStringList known{u"font-size"_s,  u"color"_s,         u"background-color"_s,
                                u"padding"_s,    u"margin"_s,        u"width"_s,
                                u"font-style"_s, u"letter-spacing"_s};
        const bool isKnown = known.contains(property);
        const bool fits = isKnown && (sizes.match(value).hasMatch() || words.contains(value));
        return {{{u"result"_s, QJsonObject{{u"value"_s, QJsonArray{isKnown, fits}}}}}};
    }
    int numberOf(const QJsonObject &params) const
    {
        return params.value("nodeId"_L1).toInt() - firstNodeId;
    }

    QJsonArray computed(const Element &element) const
    {
        QHash<QString, QString> styles{{u"font-size"_s, u"16px"_s},
                                       {u"color"_s, u"rgb(0, 0, 0)"_s},
                                       {u"background-color"_s, u"rgba(0, 0, 0, 0)"_s}};
        styles.insert(element.computed);
        for (const QString &part : element.style.value_or(QString()).split(u';')) {
            const QString name = part.section(u':', 0, 0).trimmed();
            QString value = part.section(u':', 1).trimmed();
            value = words.value(value, value);
            if (value.startsWith(u'#')) {
                const double alpha = value.size() == 9 ? value.sliced(7, 2).toInt(nullptr, 16) / 255.0 : 1;
                value = u"rgba(%1, %2, %3, %4)"_s.arg(value.sliced(1, 2).toInt(nullptr, 16))
                                .arg(value.sliced(3, 2).toInt(nullptr, 16))
                                .arg(value.sliced(5, 2).toInt(nullptr, 16)).arg(alpha, 0, 'g', 17);
            }
            if (name == "padding"_L1) {
                for (const auto &side : {"-top"_L1, "-right"_L1, "-bottom"_L1, "-left"_L1})
                    styles.insert(name + side, value);
            } else if (!name.isEmpty()) {
                styles.insert(name, value);
            }
        }
        styles.insert(important);
        QJsonArray list;
        for (auto it = styles.cbegin(); it != styles.cend(); ++it)
            list.append(QJsonObject{{u"name"_s, it.key()}, {u"value"_s, it.value()}});
        return list;
    }

    QJsonObject inlineStyle(int element) const
    {
        const QString text = elements[element].style.value_or(QString());
        return {{u"styleSheetId"_s, QString::number(element)},
                {u"cssText"_s, text},
                {u"range"_s, QJsonObject{{u"endColumn"_s, text.size()}}}};
    }

    Answer set(const QJsonObject &params)
    {
        const QJsonValue edit = params["edits"_L1][0];
        const int element = edit["styleSheetId"_L1].toString().toInt();
        // A range that no longer fits is how the browser notices an old text.
        if (!refusal.isEmpty() || edit["range"_L1] != inlineStyle(element).value("range"_L1))
            return {.refusal = refusal.isEmpty() ? u"Range does not match"_s : refusal};
        const QString text = edit["text"_L1].toString();
        elements[element].style = text;
        event(u"DOM.attributeModified"_s,
              {{u"nodeId"_s, firstNodeId + element}, {u"name"_s, u"style"_s}, {u"value"_s, text}});
        return {{{u"styles"_s, QJsonArray{inlineStyle(element)}}}};
    }
};

class TestStyleModel : public QObject
{
    Q_OBJECT

private:
    static constexpr int H1 = 1;
    static constexpr int P = 2;
    enum Row { FontSize, Color, Background, Padding };

    std::unique_ptr<StyledPage> m_page;
    std::unique_ptr<PageInspector> m_inspector;
    std::unique_ptr<EditSteps> m_steps;
    std::unique_ptr<StyleModel> m_model;
    std::unique_ptr<QAbstractItemModelTester> m_tester;

    QVariant value(int row, StyleModel::Role role = StyleModel::ValueRole) const
    {
        return m_model->data(m_model->index(row), role);
    }
    QString previous(int row) const { return value(row, StyleModel::PreviousRole).toString(); }
    std::optional<QString> style(int element) const { return m_page->elements[element].style; }
    void pointAt(int element)
    {
        m_page->point(element);
        m_page->answerAll();
    }
    QStringList writtenTexts() const
    {
        QStringList texts;
        for (const QJsonObject &params : m_page->sentParams(u"CSS.setStyleTexts"_s))
            texts.append(params["edits"_L1][0]["text"_L1].toString());
        return texts;
    }

private slots:
    void init()
    {
        m_page = std::make_unique<StyledPage>();
        m_page->elements = {{H1,
                             {u"h1"_s,
                              std::nullopt,
                              {{u"font-size"_s, u"48px"_s}, {u"color"_s, u"rgb(38, 54, 83)"_s}}}},
                            {P, {u"p"_s, u"padding: 8px"_s, {}}}};
        m_inspector = std::make_unique<PageInspector>(m_page.get());
        m_steps = std::make_unique<EditSteps>(
                [this](int element) { return m_page->elements.contains(element - 1000); });
        m_model = std::make_unique<StyleModel>(m_inspector.get(), m_steps.get());
        m_tester = std::make_unique<QAbstractItemModelTester>(
                m_model.get(), QAbstractItemModelTester::FailureReportingMode::QtTest);
        m_inspector->start();
        m_page->answerAll();
    }
    void cleanup()
    {
        m_tester.reset();
        m_model.reset();
        m_inspector.reset();
    }

    void roles()
    {
        const QHash<int, QByteArray> expected{
                {StyleModel::PropertyRole, "property"}, {StyleModel::ValueRole, "value"},
                {StyleModel::KindRole, "kind"},         {StyleModel::NumberRole, "number"},
                {StyleModel::UnitRole, "unit"},         {StyleModel::ColorRole, "color"},
                {StyleModel::PreviousRole, "previous"}, {StyleModel::InsistsRole, "insists"},
                {StyleModel::PiecesRole, "pieces"},     {StyleModel::EditedRole, "edited"},
                {StyleModel::ProblemRole, "problem"},   {StyleModel::ChangedRole, "changed"},
        };
        QCOMPARE(m_model->roleNames(), expected);
    }

    void pointedElement()
    {
        QCOMPARE(m_model->label(), QString());
        QCOMPARE(m_model->rowCount(), 0);
        QSignalSpy labels(m_model.get(), &StyleModel::labelChanged);
        pointAt(H1);
        QCOMPARE(m_model->label(), u"h1"_s);
        QCOMPARE(labels.count(), 1);
        QCOMPARE(m_model->rowCount(), 3);
        QCOMPARE(value(FontSize, StyleModel::PropertyRole), u"font-size"_s);
        QCOMPARE(value(FontSize), u"48px"_s);
        QCOMPARE(value(FontSize, StyleModel::KindRole), u"number"_s);
        QCOMPARE(value(FontSize, StyleModel::NumberRole), 48);
        QCOMPARE(value(FontSize, StyleModel::UnitRole), u"px"_s);
        QCOMPARE(previous(FontSize), QString());
        QCOMPARE(value(Color), u"#263653"_s);
        QCOMPARE(value(Color, StyleModel::KindRole), u"color"_s);
        QCOMPARE(value(Color, StyleModel::ColorRole), u"#263653"_s);

        pointAt(P);
        QCOMPARE(m_model->label(), u"p"_s);
        QCOMPARE(value(Padding), u"8px"_s);
        m_page->point(0);
        QCOMPARE(m_model->label(), QString());
        QCOMPARE(m_model->rowCount(), 0);
    }

    // For example because the window was resized.
    void newSizeOnThePage()
    {
        pointAt(H1);
        m_page->elements[H1].computed.insert(u"width"_s, u"200px"_s);
        m_page->elements[H1].computed.insert(u"font-size"_s, u"30px"_s);
        m_page->point(H1);
        m_page->answerAll();
        QCOMPARE(value(FontSize), u"48px"_s);
        m_page->point(H1, 20);
        m_page->answerAll();
        QCOMPARE(value(FontSize), u"30px"_s);
    }

    void refreshReconcilesMembership_data()
    {
        QTest::addColumn<bool>("reselect");
        QTest::newRow("page changes selected element") << false;
        QTest::newRow("return before other selection finishes") << true;
    }

    void refreshReconcilesMembership()
    {
        QFETCH(bool, reselect);
        pointAt(H1);
        QPersistentModelIndex font(m_model->index(FontSize));
        QSignalSpy resets(m_model.get(), &QAbstractItemModel::modelReset);
        if (reselect) {
            m_page->point(P);
            QVERIFY(m_page->answerNext());
            QVERIFY(m_page->answerNext());
        }
        m_page->setStyleByPage(H1, u"padding: 8px"_s);
        if (reselect)
            m_page->point(H1);
        m_page->answerAll();
        QCOMPARE(m_model->label(), u"h1"_s);
        QCOMPARE(m_model->rowCount(), 4);
        QCOMPARE(value(Padding), u"8px"_s);
        QCOMPARE(resets.count(), 0);
        QVERIFY(font.isValid());
        QCOMPARE(font.data(StyleModel::PropertyRole).toString(), u"font-size"_s);
    }

    void refreshReadsAutomaticClassification()
    {
        m_page->scripts[u"Runtime.callFunctionOn"_s] = [](const QJsonObject &) {
            return ScriptedPage::Answer{
                    {{u"result"_s, QJsonObject{{u"value"_s, QJsonArray{}}}}}};
        };
        m_page->elements[H1].computed.insert(u"width"_s, u"100px"_s);
        pointAt(H1);
        QCOMPARE(m_model->rowCount(), 4);
        m_page->scripts[u"Runtime.callFunctionOn"_s] = [](const QJsonObject &) {
            return ScriptedPage::Answer{
                    {{u"result"_s, QJsonObject{{u"value"_s, QJsonArray{u"width"_s}}}}}};
        };
        m_page->setStyleByPage(H1, u"width: auto"_s);
        m_page->answerAll();
        QCOMPARE(m_model->rowCount(), 3);
    }

    void stylesThatAreNotReadyYet()
    {
        cleanup();
        m_inspector = std::make_unique<PageInspector>(m_page.get());
        m_steps = std::make_unique<EditSteps>(
                [this](int element) { return m_page->elements.contains(element - 1000); });
        m_model = std::make_unique<StyleModel>(m_inspector.get(), m_steps.get());
        m_inspector->start();
        // Everything is answered except CSS.enable, which waits for style sheets.
        ScriptedPage::Request slow;
        for (qsizetype i = 0; i < m_page->waiting.size(); ++i) {
            if (m_page->waiting[i].method == "CSS.enable"_L1)
                slow = m_page->waiting.takeAt(i);
        }
        pointAt(H1);
        QCOMPARE(m_model->rowCount(), 0);
        m_page->answer(slow.id, {});
        m_page->answerAll();
        QCOMPARE(m_model->label(), u"h1"_s);
    }

    void stepsBack()
    {
        pointAt(H1);
        // One drag is one step.
        m_model->choose();
        for (int px = 49; px <= 60; ++px)
            m_model->setNumber(FontSize, px);
        m_model->choose();
        m_model->setNumber(FontSize, 70);
        m_model->setColor(Color, u"#ff0000"_s);
        m_page->answerAll();
        m_steps->undo();
        QCOMPARE(value(Color), u"#263653"_s);
        m_page->answerAll();
        QCOMPARE(style(H1), u"font-size: 70px;"_s);

        // Also while another element is shown.
        pointAt(P);
        m_steps->undo();
        m_page->answerAll();
        QCOMPARE(style(H1), u"font-size: 60px;"_s);
        m_steps->undo();
        m_page->answerAll();
        QCOMPARE(m_page->elements[H1].style, std::nullopt);
        QVERIFY(!m_steps->canUndo());
    }

    // Taking one change back is a step too, and can be taken back itself.
    void stepsBackOverAnUndo()
    {
        pointAt(H1);
        m_model->setNumber(FontSize, 60);
        m_page->answerAll();
        m_model->undo(FontSize);
        m_page->answerAll();
        QCOMPARE(m_page->elements[H1].style, std::nullopt);
        pointAt(P);
        pointAt(H1);
        m_steps->undo();
        QCOMPARE(value(FontSize), u"60px"_s);
        QCOMPARE(previous(FontSize), u"48px"_s);
        m_page->answerAll();
        QCOMPARE(style(H1), u"font-size: 60px;"_s);
        QVERIFY(m_model->isChanged(m_page->firstNodeId + H1));
        m_steps->undo();
        m_page->answerAll();
        QCOMPARE(value(FontSize), u"48px"_s);
        QVERIFY(!m_model->isChanged(m_page->firstNodeId + H1));
    }

    void quickChangesSendTheNewest()
    {
        pointAt(H1);
        m_page->sent.clear();
        for (int px = 49; px <= 78; ++px)
            m_model->setNumber(FontSize, px);
        QCOMPARE(value(FontSize), u"78px"_s);
        QCOMPARE(previous(FontSize), u"48px"_s);
        QCOMPARE(m_page->waiting.size(), 1);
        m_page->answerAll();
        // The first request asked for the present text.
        QCOMPARE(writtenTexts(), QStringList{u"font-size: 78px;"_s});
        QCOMPARE(style(H1), u"font-size: 78px;"_s);

        // From now on the text is known: the first value goes out at once.
        m_page->sent.clear();
        for (int px = 77; px >= 50; --px) {
            m_model->setNumber(FontSize, px);
            QCOMPARE(m_page->waiting.size(), 1);
        }
        m_page->answerAll();
        QCOMPARE(writtenTexts(), QStringList({u"font-size: 77px;"_s, u"font-size: 50px;"_s}));
        QCOMPARE(m_page->sentMethods(),
                  QStringList({u"CSS.setStyleTexts"_s, u"CSS.setStyleTexts"_s,
                               u"CSS.getComputedStyleForNode"_s, u"DOM.resolveNode"_s,
                               u"Runtime.callFunctionOn"_s, u"Runtime.releaseObject"_s}));
        QCOMPARE(previous(FontSize), u"48px"_s);
    }

    void slowDragSendsEveryStep()
    {
        pointAt(H1);
        for (int px = 49; px <= 78; ++px) {
            m_model->setNumber(FontSize, px);
            m_page->answerAll();
        }
        QCOMPARE(writtenTexts().size(), 30);
        QCOMPARE(writtenTexts().constLast(), u"font-size: 78px;"_s);
    }

    void neverTwoChangesUnderWay()
    {
        pointAt(H1);
        for (int step = 0; step < 200; ++step) {
            m_model->setNumber(FontSize, 50 + step);
            m_model->setColor(Color, step % 2 ? u"#ff0000"_s : u"#00ff00"_s);
            qsizetype changes = 0;
            for (const ScriptedPage::Request &request : std::as_const(m_page->waiting))
                changes += request.method == "CSS.setStyleTexts"_L1;
            QVERIFY(changes <= 1);
            if (step % 3 == 0)
                m_page->answerNext();
        }
        m_page->answerAll();
        QCOMPARE(style(H1), u"font-size: 249px; color: #FF0000;"_s);
        QCOMPARE(value(FontSize), u"249px"_s);
        QCOMPARE(value(Color), u"#FF0000"_s);
    }

    void undoRestoresTheText()
    {
        const QString original = u"/* mine */ PADDING:8px;color :#ff0000"_s;
        m_page->elements[P].style = original;
        pointAt(P);
        m_model->setNumber(FontSize, 30);
        m_model->setColor(Color, u"#0000ff"_s);
        m_page->answerAll();
        QCOMPARE(style(P), u"/* mine */ PADDING:8px;color :#0000FF; font-size: 30px;"_s);
        m_model->undo(Color);
        QCOMPARE(previous(Color), QString());
        m_page->answerAll();
        QCOMPARE(style(P), u"/* mine */ PADDING:8px;color :#ff0000; font-size: 30px;"_s);
        QCOMPARE(value(FontSize), u"30px"_s);
        m_model->undo(FontSize);
        QCOMPARE(value(FontSize), u"16px"_s);
        m_page->answerAll();
        QCOMPARE(style(P), original);
        // Nothing left to undo.
        m_page->sent.clear();
        m_model->undo(FontSize);
        QCOMPARE(m_page->sent.size(), 0);
    }

    void undoRemovesAnAttributeThatWasNotThere()
    {
        pointAt(H1);
        for (int round = 0; round < 2; ++round) {
            m_model->setNumber(FontSize, 60);
            m_page->answerAll();
            m_model->undo(FontSize);
            m_page->answerAll();
            QCOMPARE(style(H1), std::nullopt);
            QCOMPARE(value(FontSize), u"48px"_s);
        }
        m_page->elements[P].style = u""_s;
        pointAt(P);
        m_model->setNumber(FontSize, 60);
        m_page->answerAll();
        m_model->undo(FontSize);
        m_page->answerAll();
        QCOMPARE(style(P), u""_s);
    }

    void undoDuringADrag()
    {
        pointAt(H1);
        m_model->setNumber(FontSize, 60);
        m_page->answerNext();
        m_model->setNumber(FontSize, 61);
        m_model->undo(FontSize);
        QCOMPARE(value(FontSize), u"48px"_s);
        // Pulled again at once: the value before it all is still the right one to go back to.
        m_model->setNumber(FontSize, 70);
        QCOMPARE(previous(FontSize), u"48px"_s);
        m_model->undo(FontSize);
        m_page->answerAll();
        QCOMPARE(style(H1), std::nullopt);
        QCOMPARE(value(FontSize), u"48px"_s);
    }

    // Types all of a piece letter by letter, as after selecting it.
    void type(const QString &text)
    {
        for (int length = 1; length <= text.size(); ++length)
            m_model->edit(text.first(length));
        m_page->answerAll();
    }
    QString pieceText(int row, int piece = 0) const
    {
        const QVariantMap part = value(row, StyleModel::PiecesRole).toList().value(piece).toMap();
        return part.value(u"text"_s).toString() + part.value(u"unit"_s).toString()
                + (part.value(u"wrong"_s).toBool() ? u"!"_s : QString());
    }
    QString problem(int row) const { return value(row, StyleModel::ProblemRole).toString(); }

    void typingASize()
    {
        pointAt(H1);
        QSignalSpy editing(m_model.get(), &StyleModel::editingChanged);
        QCOMPARE(m_model->startEdit(FontSize, 0), u"48"_s);
        QCOMPARE(value(FontSize, StyleModel::EditedRole).toInt(), 0);
        QCOMPARE(value(Color, StyleModel::EditedRole).toInt(), -1);
        type(u"64"_s);
        QCOMPARE(pieceText(FontSize), u"64px"_s);
        QCOMPARE(style(H1), u"font-size: 64px;"_s);
        QCOMPARE(previous(FontSize), u"48px"_s);
        // The field may be empty for a moment.
        type(QString());
        m_model->edit(QString());
        QCOMPARE(problem(FontSize), QString());
        QCOMPARE(style(H1), u"font-size: 64px;"_s);
        type(u"2em"_s);
        QCOMPARE(pieceText(FontSize), u"2em"_s);
        QCOMPARE(style(H1), u"font-size: 2em;"_s);
        m_model->endEdit();
        // What it is on this page.
        QCOMPARE(pieceText(FontSize), u"32px"_s);
        QCOMPARE(editing.size(), 2);
        QVERIFY(!m_model->isEditing());
        // All of it is one step.
        m_steps->undo();
        m_page->answerAll();
        QCOMPARE(style(H1), std::nullopt);
        QCOMPARE(pieceText(FontSize), u"48px"_s);
        QVERIFY(!m_steps->canUndo());
    }

    // The page keeps the last one that made sense, and what was typed stays to be seen.
    void typingNoColor()
    {
        pointAt(H1);
        QVERIFY(m_model->startEdit(Color, 0).isValid());
        type(u"red"_s);
        type(u"redd"_s);
        QCOMPARE(problem(Color), u"color"_s);
        QCOMPARE(pieceText(Color), u"redd!"_s);
        QCOMPARE(style(H1), u"color: red;"_s);
        m_model->endEdit();
        QCOMPARE(pieceText(Color), u"redd!"_s);
        // It goes on where it was.
        QCOMPARE(m_model->startEdit(Color, 0), u"redd"_s);
        type(u"#00ff00"_s);
        QCOMPARE(problem(Color), QString());
        m_model->endEdit();
        QCOMPARE(pieceText(Color), u"#00FF00"_s);
        QCOMPARE(value(Color, StyleModel::ColorRole).toString().toLower(), u"#00ff00"_s);

        // Nothing but rubbish can be taken back, too.
        QVERIFY(m_model->startEdit(FontSize, 0).isValid());
        type(u"big"_s);
        QCOMPARE(problem(FontSize), u"size"_s);
        m_model->endEdit();
        m_steps->undo();
        QCOMPARE(problem(FontSize), QString());
        QCOMPARE(pieceText(FontSize), u"48px"_s);
        QVERIFY(m_model->startEdit(FontSize, 0).isValid());
        type(u"big"_s);
        m_model->endEdit();
        m_model->undo(FontSize);
        QCOMPARE(pieceText(FontSize), u"48px"_s);
        // Another element, and back.
        QVERIFY(m_model->startEdit(FontSize, 0).isValid());
        type(u"big"_s);
        pointAt(P);
        QVERIFY(!m_model->isEditing());
        pointAt(H1);
        QCOMPARE(problem(FontSize), QString());
    }

    // The page answers after the typing has ended.
    void slowCheck()
    {
        pointAt(H1);
        QVERIFY(m_model->startEdit(FontSize, 0).isValid());
        m_model->edit(u"6"_s);
        m_model->edit(u"64"_s);
        m_model->endEdit();
        QCOMPARE(pieceText(FontSize), u"64px"_s);
        m_page->answerAll();
        QCOMPARE(style(H1), u"font-size: 64px;"_s);
        QCOMPARE(pieceText(FontSize), u"64px"_s);
        QCOMPARE(problem(FontSize), QString());
    }

    void escape()
    {
        pointAt(H1);
        m_model->setNumber(FontSize, 60);
        m_page->answerAll();
        QVERIFY(m_model->startEdit(FontSize, 0).isValid());
        type(u"7"_s);
        QCOMPARE(style(H1), u"font-size: 7px;"_s);
        m_model->cancelEdit();
        m_page->answerAll();
        QCOMPARE(style(H1), u"font-size: 60px;"_s);
        QCOMPARE(pieceText(FontSize), u"60px"_s);
        // It is no step.
        m_steps->undo();
        m_page->answerAll();
        QCOMPARE(style(H1), std::nullopt);
        QVERIFY(!m_steps->canUndo());
        QVERIFY(m_model->startEdit(FontSize, 0).isValid());
        m_model->cancelEdit();
        QVERIFY(!m_steps->canUndo());
    }

    void severalNumbers()
    {
        pointAt(P);
        QCOMPARE(m_model->startEdit(Padding, 0), u"8"_s);
        type(u"1px 2"_s);
        m_model->endEdit();
        m_page->elements[P].computed = {{u"margin-top"_s, u"1px"_s},
                                        {u"margin-right"_s, u"2px"_s},
                                        {u"margin-bottom"_s, u"3px"_s},
                                        {u"margin-left"_s, u"2px"_s}};
        pointAt(H1);
        pointAt(P);
        const int margin = 4;
        QCOMPARE(value(margin), u"1px 2px 3px"_s);
        QCOMPARE(m_model->startEdit(margin, 1), u"2"_s);
        type(u"auto"_s);
        QCOMPARE(pieceText(margin, 0), u"1px"_s);
        QCOMPARE(pieceText(margin, 1), u"auto!"_s);
        type(u"5"_s);
        QVERIFY(style(P)->contains(u"margin: 1px 5px 3px;"));
        m_model->endEdit();
        m_model->setPieceNumber(margin, 2, -4.004);
        m_page->answerAll();
        QVERIFY(style(P)->contains(u"margin: 1px 2px -4px;"));
        m_model->setPieceNumber(margin, 7, 4);
        QCOMPARE(m_page->waiting.size(), 0);
    }

    void addingALine()
    {
        pointAt(H1);
        const int rows = m_model->rowCount();
        QCOMPARE(m_model->startLine(), QString());
        QVERIFY(m_model->hasLine());
        QVERIFY(m_model->typesLine());
        type(u"font-stile"_s);
        QCOMPARE(m_model->lineProblem(), QString());
        type(u"font-stile: italic"_s);
        QCOMPARE(m_model->lineProblem(), u"property"_s);
        type(u"font-style: italic"_s);
        QCOMPARE(m_model->lineProblem(), QString());
        QCOMPARE(style(H1), u"font-style: italic;"_s);
        QCOMPARE(m_model->rowCount(), rows);
        m_model->endEdit();
        m_page->answerAll();
        QVERIFY(!m_model->hasLine());
        QCOMPARE(m_model->rowCount(), rows + 1);
        QCOMPARE(value(rows, StyleModel::PropertyRole), u"font-style"_s);
        QCOMPARE(pieceText(rows), u"italic"_s);
        QCOMPARE(previous(rows), QString());
        QCOMPARE(value(rows, StyleModel::ChangedRole), true);

        // An added number can be dragged, and goes below nothing.
        QCOMPARE(m_model->startLine(), QString());
        type(u"letter-spacing: 3px"_s);
        m_model->endEdit();
        m_page->answerAll();
        m_model->setPieceNumber(rows + 1, 0, -2);
        m_page->answerAll();
        QCOMPARE(style(H1), u"font-style: italic; letter-spacing: -2px;"_s);

        m_model->undo(rows);
        m_page->answerAll();
        QCOMPARE(m_model->rowCount(), rows + 1);
        QCOMPARE(style(H1), u"letter-spacing: -2px;"_s);
        for (const auto &wanted :
             {u"letter-spacing: -2px; font-style: italic;"_s,
              u"letter-spacing: 3px; font-style: italic;"_s, u"font-style: italic;"_s}) {
            m_steps->undo();
            m_page->answerAll();
            QCOMPARE(style(H1), wanted);
        }
        m_steps->undo();
        m_page->answerAll();
        QCOMPARE(style(H1), std::nullopt);
        QCOMPARE(m_model->rowCount(), rows);
        QVERIFY(!m_steps->canUndo());
    }

    // The line changes a property that has a row, then another one.
    void lineForAShownProperty()
    {
        pointAt(H1);
        m_model->setNumber(FontSize, 60);
        m_page->answerAll();
        (void)m_model->startLine();
        type(u"font-size: 20px"_s);
        QCOMPARE(pieceText(FontSize), u"20px"_s);
        type(u"color: red"_s);
        QCOMPARE(pieceText(FontSize), u"60px"_s);
        QCOMPARE(pieceText(Color), u"#FF0000"_s);
        type(u"color: rod"_s);
        QCOMPARE(m_model->lineProblem(), u"color"_s);
        m_model->endEdit();
        QVERIFY(m_model->hasLine());
        QCOMPARE(m_model->startLine(), u"color: rod"_s);
        m_model->cancelEdit();
        m_page->answerAll();
        QVERIFY(!m_model->hasLine());
        QCOMPARE(style(H1), u"font-size: 60px;"_s);

        (void)m_model->startLine();
        type(u"color"_s);
        m_model->endEdit();
        QCOMPARE(m_model->lineProblem(), u"line"_s);
        m_model->undoLine();
        QVERIFY(!m_model->hasLine());
        (void)m_model->startLine();
        m_model->endEdit();
        QVERIFY(!m_model->hasLine());
        QCOMPARE(style(H1), u"font-size: 60px;"_s);
    }

    // A word has another look on the page, which is no insisting. Its own value is.
    void insistingOnTypedValues_data()
    {
        QTest::addColumn<bool>("insists");
        QTest::newRow("taken") << false;
        QTest::newRow("kept") << true;
    }
    void insistingOnTypedValues()
    {
        QFETCH(bool, insists);
        if (insists)
            m_page->important.insert(u"font-size"_s, u"48px"_s);
        pointAt(H1);
        QVERIFY(m_model->startEdit(FontSize, 0).isValid());
        type(u"2em"_s);
        m_model->endEdit();
        QTest::qWait(700);
        m_page->answerAll();
        QTest::qWait(700);
        m_page->answerAll();
        QCOMPARE(value(FontSize, StyleModel::InsistsRole).toBool(), insists);
        QCOMPARE(problem(FontSize), QString());
    }

    void draggingBackIsUndo()
    {
        pointAt(H1);
        m_model->setNumber(FontSize, 60);
        m_page->answerAll();
        m_model->setNumber(FontSize, 48);
        QCOMPARE(previous(FontSize), QString());
        m_page->answerAll();
        QCOMPARE(style(H1), std::nullopt);
    }

    void refusedChange()
    {
        pointAt(H1);
        m_page->refusal = u"no"_s;
        m_model->setNumber(FontSize, 60);
        m_page->answerAll();
        QCOMPARE(value(FontSize), u"48px"_s);
        QCOMPARE(previous(FontSize), QString());
        m_page->refusal.clear();
        m_model->setNumber(FontSize, 62);
        m_page->answerAll();
        m_page->refusal = u"no"_s;
        m_model->setNumber(FontSize, 70);
        m_model->setNumber(FontSize, 71);
        m_page->answerAll();
        // Back to the last value that worked.
        QCOMPARE(value(FontSize), u"62px"_s);
        QCOMPARE(previous(FontSize), u"48px"_s);
        QCOMPARE(style(H1), u"font-size: 62px;"_s);
    }

    void changeWithoutEffect()
    {
        m_page->important.insert(u"font-size"_s, u"48px"_s);
        pointAt(H1);
        m_model->setNumber(FontSize, 60);
        QCOMPARE(value(FontSize), u"60px"_s);
        m_page->answerAll();
        QCOMPARE(value(FontSize), u"48px"_s);
        // It is in the page's source, so it can be taken back.
        QCOMPARE(previous(FontSize), u"48px"_s);
        // At first it may only be on its way to the new value.
        const auto insists = [this] { return value(FontSize, StyleModel::InsistsRole).toBool(); };
        QVERIFY(!insists());
        QTRY_VERIFY(m_page->answerNext() || insists());
        QTRY_VERIFY((m_page->answerAll(), insists()));
        m_model->undo(FontSize);
        m_page->answerAll();
        QCOMPARE(style(H1), std::nullopt);
        QVERIFY(!insists());
    }

    // A returned number alone is not the warning's completion condition.
    // Control replies instead of depending on which poll of a real page wins.
    void insistenceNeedsTwoComputedAnswers_data()
    {
        QTest::addColumn<bool>("converges");
        QTest::newRow("page keeps its value") << false;
        QTest::newRow("transition reaches the wish") << true;
    }
    void insistenceNeedsTwoComputedAnswers()
    {
        QFETCH(bool, converges);
        m_page->important.insert(u"font-size"_s, u"48px"_s);
        pointAt(H1);
        QList<QPair<int, bool>> published;
        connect(m_model.get(), &QAbstractItemModel::dataChanged, this, [&] {
            published.append({value(FontSize, StyleModel::NumberRole).toInt(),
                              value(FontSize, StyleModel::InsistsRole).toBool()});
        });
        m_model->setNumber(FontSize, 60);
        m_page->answerAll();
        QCOMPARE(value(FontSize, StyleModel::NumberRole).toInt(), 48);
        // This is a real published state, not a poll between two synchronous signals.
        QVERIFY(!value(FontSize, StyleModel::InsistsRole).toBool());
        QVERIFY(published.contains({48, false}));
        if (converges)
            m_page->important.insert(u"font-size"_s, u"60px"_s);
        m_page->setStyleByPage(H1, *style(H1));
        QVERIFY(!m_page->waiting.isEmpty());
        // The confirmation reply has not arrived, so no warning is justified yet.
        QVERIFY(!value(FontSize, StyleModel::InsistsRole).toBool());
        m_page->answerAll();
        QCOMPARE(value(FontSize, StyleModel::InsistsRole).toBool(), !converges);
        QCOMPARE(value(FontSize, StyleModel::NumberRole).toInt(), converges ? 60 : 48);
        if (!converges)
            QCOMPARE(published.last(), qMakePair(48, true));
    }

    void newWishDropsTheOldWarning_data()
    {
        QTest::addColumn<bool>("color");
        QTest::addColumn<bool>("undo");
        QTest::newRow("number") << false << false;
        QTest::newRow("color") << true << false;
        QTest::newRow("undo number") << false << true;
        QTest::newRow("undo color") << true << true;
    }
    void newWishDropsTheOldWarning()
    {
        QFETCH(bool, color);
        QFETCH(bool, undo);
        const int row = color ? Color : FontSize;
        const QString confirmed = color ? u"#FF0000"_s : u"30px"_s;
        m_page->important.insert(color ? u"color"_s : u"font-size"_s,
                                 color ? u"rgb(255, 0, 0)"_s : u"30px"_s);
        pointAt(H1);
        if (color)
            m_model->setColor(row, u"#00FF00"_s);
        else
            m_model->setNumber(row, 40);
        m_page->answerAll();
        QTRY_VERIFY((m_page->answerAll(), value(row, StyleModel::InsistsRole).toBool()));
        QCOMPARE(value(row), confirmed);

        bool wrongValueWithWarning = false;
        connect(m_model.get(), &QAbstractItemModel::dataChanged, this, [&] {
            if (value(row, StyleModel::InsistsRole).toBool() && value(row).toString() != confirmed)
                wrongValueWithWarning = true;
        });
        // No reply to the new wish yet. The old warning must not describe this value.
        if (undo)
            m_model->undo(row);
        else if (color)
            m_model->setColor(row, u"#0000FF"_s);
        else
            m_model->setNumber(row, 50);
        QVERIFY(!wrongValueWithWarning);
        QVERIFY(!value(row, StyleModel::InsistsRole).toBool());
        QCOMPARE(value(row), undo ? confirmed : color ? u"#0000FF"_s : u"50px"_s);
        m_page->answerAll();
        QCOMPARE(value(row), confirmed);
    }

    void refreshFromBeforeAChangeArrivesAfterIt_data()
    {
        QTest::addColumn<bool>("duringChoice");
        QTest::newRow("before choosing") << false;
        QTest::newRow("while choosing") << true;
    }
    void refreshFromBeforeAChangeArrivesAfterIt()
    {
        QFETCH(bool, duringChoice);
        pointAt(H1);
        ScriptedPage::Request reading;
        ScriptedPage::Answer oldAnswer;
        const auto startReading = [&] {
            m_page->setStyleByPage(H1, u"font-size: 30px;"_s);
            QVERIFY(!m_page->waiting.isEmpty());
            reading = m_page->waiting.takeFirst();
            oldAnswer = m_page->scripts.value(reading.method)(reading.params);
        };
        if (duringChoice)
            connect(m_model.get(), &StyleModel::chosen, this, startReading);
        else
            startReading();

        m_model->setNumber(FontSize, 50);
        QCOMPARE(reading.method, u"CSS.getComputedStyleForNode"_s);
        m_page->answerAll();
        QCOMPARE(value(FontSize, StyleModel::NumberRole).toInt(), 50);
        QCOMPARE(style(H1), u"font-size: 50px;"_s);
        // The old computed value is delivered only after the new edit has settled.
        m_page->answer(reading.id, oldAnswer);
        QCOMPARE(value(FontSize, StyleModel::NumberRole).toInt(), 50);
        m_page->answerAll();
        QCOMPARE(value(FontSize, StyleModel::NumberRole).toInt(), 50);
        QVERIFY(!value(FontSize, StyleModel::InsistsRole).toBool());
    }

    void acceptedChangeDoesNotInsist()
    {
        pointAt(H1);
        m_model->setNumber(FontSize, 60);
        m_page->answerAll();
        QTest::qWait(800);
        m_page->answerAll();
        QVERIFY(!value(FontSize, StyleModel::InsistsRole).toBool());
    }

    void pageChangesTheSameAttribute()
    {
        pointAt(H1);
        m_model->setNumber(FontSize, 60);
        m_page->answerAll();
        m_page->setStyleByPage(H1, u"font-size: 60px; color: #0000ff;"_s);
        m_page->answerAll();
        QCOMPARE(value(Color), u"#0000FF"_s);
        m_model->setNumber(FontSize, 61);
        m_page->answerAll();
        QCOMPARE(style(H1), u"color: #0000ff; font-size: 61px;"_s);
        m_model->undo(FontSize);
        m_page->answerAll();
        QCOMPARE(style(H1), u"color: #0000ff;"_s);
    }

    // The page is faster than the news about it.
    void pageChangesTheAttributeUnnoticed()
    {
        pointAt(H1);
        m_model->setNumber(FontSize, 60);
        m_page->answerAll();
        m_page->elements[H1].style = u"font-size: 60px; color: #0000ff;"_s;
        m_model->setNumber(FontSize, 61);
        m_page->answerAll();
        QCOMPARE(style(H1), u"color: #0000ff; font-size: 61px;"_s);
    }

    void changesBelongToTheirElement()
    {
        pointAt(H1);
        m_model->setNumber(FontSize, 60);
        // Not answered yet, and the mouse is already somewhere else.
        pointAt(P);
        QCOMPARE(style(H1), u"font-size: 60px;"_s);
        QCOMPARE(style(P), u"padding: 8px"_s);
        QCOMPARE(previous(FontSize), QString());
        m_model->setNumber(Padding, 0);
        m_page->answerAll();
        QCOMPARE(value(Padding), u"0px"_s);
        pointAt(H1);
        QCOMPARE(value(FontSize), u"60px"_s);
        QCOMPARE(previous(FontSize), u"48px"_s);
        // Zero, but changed: it can still be undone.
        pointAt(P);
        QCOMPARE(m_model->rowCount(), 4);
        QCOMPARE(previous(Padding), u"8px"_s);
        m_model->undo(Padding);
        m_page->answerAll();
        QCOMPARE(style(P), u"padding: 8px"_s);
    }

    void idsExpireDuringADrag()
    {
        pointAt(H1);
        m_model->setNumber(FontSize, 60);
        m_page->answerNext();
        m_model->setNumber(FontSize, 75);
        m_page->waiting.clear();
        m_page->firstNodeId = 500;
        m_page->event(u"DOM.documentUpdated"_s);
        QCOMPARE(m_model->rowCount(), 0);
        m_page->answerAll();
        // The last value still arrives.
        QCOMPARE(style(H1), u"font-size: 75px;"_s);
        QCOMPARE(value(FontSize), u"75px"_s);
        QCOMPARE(previous(FontSize), u"48px"_s);
    }

    void newIdsWhileLookingElsewhere()
    {
        pointAt(H1);
        m_model->setNumber(FontSize, 60);
        m_page->answerAll();
        QSignalSpy changed(m_model.get(), &StyleModel::elementChanged);
        m_model->setNumber(FontSize, 75);
        m_page->point(P);
        m_page->waiting.clear();
        m_page->firstNodeId = 500;
        m_page->event(u"DOM.documentUpdated"_s);
        m_page->answerAll();
        QCOMPARE(style(H1), u"font-size: 75px;"_s);
        QCOMPARE(m_model->label(), u"p"_s);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(changed[0], QVariantList({500 + H1, true}));

        // An element that is gone is not told, and hurts nobody.
        m_page->elements.remove(H1);
        m_page->event(u"DOM.documentUpdated"_s);
        m_page->answerAll();
        QCOMPARE(changed.count(), 1);
    }

    void tellsWhichElementsAreChanged()
    {
        QSignalSpy changed(m_model.get(), &StyleModel::elementChanged);
        const QVariantList first{100 + H1, true};
        const QVariantList last{100 + H1, false};
        pointAt(H1);
        QCOMPARE(changed.count(), 0);
        for (int px = 50; px < 60; ++px) {
            m_model->setNumber(FontSize, px);
            m_page->answerAll();
        }
        m_model->setColor(Color, u"#ff0000"_s);
        m_page->answerAll();
        QCOMPARE(changed.count(), 1);
        QCOMPARE(changed[0], first);
        m_model->undo(FontSize);
        m_page->answerAll();
        pointAt(P);
        pointAt(H1);
        QCOMPARE(changed.count(), 1);
        m_model->undo(Color);
        m_page->answerAll();
        QCOMPARE(changed.count(), 2);
        QCOMPARE(changed[1], last);
        // A change that never worked is none.
        m_page->refusal = u"no"_s;
        m_model->setNumber(FontSize, 60);
        m_page->answerAll();
        QCOMPARE(changed.count(), 2);
    }

    void newPageForgetsChanges()
    {
        pointAt(H1);
        m_model->setNumber(FontSize, 60);
        m_page->answerAll();
        m_model->setNumber(FontSize, 61);
        m_page->event(u"Runtime.executionContextsCleared"_s);
        QCOMPARE(m_model->rowCount(), 0);
        m_page->waiting.clear();
        m_page->elements[H1].style.reset();
        m_page->event(u"DOM.documentUpdated"_s);
        pointAt(H1);
        // The same ids, but another page.
        QCOMPARE(value(FontSize), u"48px"_s);
        QCOMPARE(previous(FontSize), QString());
        QCOMPARE(style(H1), std::nullopt);
    }

    void whatCanNotBeSet()
    {
        m_page->elements[P].computed = {{u"margin-top"_s, u"1px"_s}};
        pointAt(P);
        const int margin = 4;
        QCOMPARE(value(margin, StyleModel::KindRole), u"text"_s);
        m_page->sent.clear();
        m_model->setNumber(-1, 5);
        m_model->setNumber(99, 5);
        m_model->setNumber(Color, 5);
        m_model->setNumber(margin, 5);
        m_model->setNumber(FontSize, qQNaN());
        m_model->setNumber(FontSize, qInf());
        m_model->setNumber(FontSize, 16);
        m_model->setColor(FontSize, u"#ff0000"_s);
        m_model->setColor(Color, u"nonsense"_s);
        m_model->undo(-1);
        m_model->undo(FontSize);
        QCOMPARE(m_page->sent.size(), 0);
        m_model->setNumber(FontSize, -20);
        QCOMPARE(value(FontSize), u"0px"_s);
        m_model->setNumber(FontSize, 20.123);
        QCOMPARE(value(FontSize), u"20.12px"_s);
    }

    void colorInPlaceOfTransparent()
    {
        pointAt(H1);
        QCOMPARE(value(Background), u"transparent"_s);
        QCOMPARE(value(Background, StyleModel::KindRole), u"color"_s);
        m_model->setColor(Background, u"#336699"_s);
        QCOMPARE(value(Background), u"#336699"_s);
        QCOMPARE(value(Background, StyleModel::PreviousRole), u"transparent"_s);
        m_page->answerAll();
        QCOMPARE(style(H1), u"background-color: #336699;"_s);

        // And back again, as a value of its own.
        m_model->setColor(Background, u"#00000000"_s);
        QCOMPARE(value(Background), u"transparent"_s);
    }

    void transparentColors()
    {
        pointAt(H1);
        m_model->setColor(Background, u"#80ff0000"_s);
        QCOMPARE(value(Background), u"#FF000080"_s);
        QCOMPARE(value(Background, StyleModel::ColorRole), u"#80FF0000"_s);
        m_page->answerAll();
        QCOMPARE(style(H1), u"background-color: #FF000080;"_s);
        QCOMPARE(value(Background), u"#FF000080"_s);
        QCOMPARE(value(Background, StyleModel::ColorRole), u"#80FF0000"_s);
    }

    void undoCleanupPreservesAnInterveningPageStyle()
    {
        pointAt(H1);
        m_model->setNumber(FontSize, 60);
        m_page->answerAll();
        m_model->undo(FontSize);
        const auto isCleanup = [](const ScriptedPage::Request &request) {
            return request.method == u"Runtime.callFunctionOn"
                    && request.params.value(u"functionDeclaration"_s).toString()
                            .contains(u"removeAttribute");
        };
        while (!m_page->waiting.isEmpty() && !isCleanup(m_page->waiting.first()))
            QVERIFY(m_page->answerNext());
        QVERIFY(!m_page->waiting.isEmpty());
        m_page->setStyleByPage(H1, u"color: blue"_s);
        m_page->answerAll();
        QCOMPARE(style(H1), u"color: blue"_s);
        QVERIFY(previous(FontSize).isEmpty());
    }

    void worksWithAnswersFromInsideSend()
    {
        m_page->answersAtOnce = true;
        pointAt(H1);
        QCOMPARE(m_model->label(), u"h1"_s);
        m_model->setNumber(FontSize, 60);
        QCOMPARE(style(H1), u"font-size: 60px;"_s);
        QCOMPARE(value(FontSize), u"60px"_s);
        m_model->undo(FontSize);
        QCOMPARE(style(H1), std::nullopt);
        QCOMPARE(value(FontSize), u"48px"_s);
    }
};

QTEST_GUILESS_MAIN(TestStyleModel)
#include "tst_stylemodel.moc"
