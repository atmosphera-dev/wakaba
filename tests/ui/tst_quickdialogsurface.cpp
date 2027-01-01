// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "../quickdialogsurface.h"

#include <QTest>

using namespace wakaba;

// Public properties are the observer's contract, independent of Qt's private popup classes.
class SurfacePopup : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool visible MEMBER visible)
    Q_PROPERTY(bool opened MEMBER opened)
    Q_PROPERTY(QQuickItem *contentItem MEMBER contentItem)

public:
    explicit SurfacePopup(QObject *parent = nullptr) : QObject(parent) { }
    bool visible = true;
    bool opened = true;
    QQuickItem *contentItem = nullptr;
};

class TestQuickDialogSurface : public QObject
{
    Q_OBJECT

private slots:
    void presentation_data()
    {
        QTest::addColumn<bool>("separate");
        QTest::addColumn<Qt::WindowModality>("modality");
        QTest::newRow("item-overlay") << false << Qt::NonModal;
        QTest::newRow("own-modeless-window") << true << Qt::NonModal;
        QTest::newRow("own-modal-window") << true << Qt::WindowModal;
    }

    void presentation()
    {
        QFETCH(bool, separate);
        QFETCH(Qt::WindowModality, modality);
        QQuickWindow owner;
        owner.resize(400, 300);
        owner.show();
        QVERIFY(QTest::qWaitForWindowExposed(&owner));
        QQuickWindow chooser;
        chooser.setTransientParent(&owner);
        chooser.setModality(modality);
        chooser.resize(200, 150);
        QQuickWindow *host = separate ? &chooser : &owner;
        if (separate) {
            chooser.show();
            QVERIFY(QTest::qWaitForWindowExposed(&chooser));
        }
        QQuickItem content(host->contentItem());
        content.setSize({100, 80});
        SurfacePopup popup;
        popup.contentItem = &content;
        const auto surface = QuickDialogSurface::capture(&popup, &owner);
        QVERIFY(surface.shown());
        QVERIFY(!surface.retired());
        QCOMPARE(surface.separateWindow, separate);
        popup.visible = false;
        popup.opened = false;
        content.setVisible(false);
        if (separate) {
            QVERIFY(!surface.retired()); // Even hidden content must not hide a ghost window.
            chooser.hide();
        }
        QTRY_VERIFY(surface.retired());
        QVERIFY(owner.isVisible());
    }

    void notShown_data()
    {
        QTest::addColumn<QByteArray>("state");
        for (const char *state : {"hidden-popup", "unopened", "hidden-content", "zero-width",
                                  "zero-height", "hidden-window", "unattached"})
            QTest::newRow(state) << QByteArray(state);
    }

    void notShown()
    {
        QFETCH(QByteArray, state);
        QQuickWindow owner;
        owner.resize(400, 300);
        owner.show();
        QVERIFY(QTest::qWaitForWindowExposed(&owner));
        QQuickItem content(owner.contentItem());
        content.setSize({100, 80});
        SurfacePopup popup;
        popup.contentItem = &content;
        if (state == "hidden-popup")
            popup.visible = false;
        else if (state == "unopened")
            popup.opened = false;
        else if (state == "hidden-content")
            content.setVisible(false);
        else if (state == "zero-width")
            content.setWidth(0);
        else if (state == "zero-height")
            content.setHeight(0);
        else if (state == "hidden-window")
            owner.hide();
        else if (state == "unattached")
            content.setParentItem(nullptr);
        QVERIFY(!QuickDialogSurface::capture(&popup, &owner).shown());
        QVERIFY(!QuickDialogSurface::capture(nullptr, &owner).shown());
        QVERIFY(!QuickDialogSurface{}.retired());
    }

    void destroyedPopupDoesNotHideGhostWindow()
    {
        QQuickWindow owner;
        owner.resize(400, 300);
        owner.show();
        QVERIFY(QTest::qWaitForWindowExposed(&owner));
        QQuickWindow chooser;
        chooser.resize(200, 150);
        chooser.setTransientParent(&owner);
        chooser.show();
        QVERIFY(QTest::qWaitForWindowExposed(&chooser));
        auto *content = new QQuickItem(chooser.contentItem());
        content->setSize({100, 80});
        auto *popup = new SurfacePopup;
        popup->contentItem = content;
        const auto surface = QuickDialogSurface::capture(popup, &owner);
        QVERIFY(surface.shown());
        delete popup;
        delete content;
        QVERIFY(surface.popup.isNull());
        QVERIFY(surface.content.isNull());
        QVERIFY(!surface.retired());
        chooser.hide();
        QTRY_VERIFY(surface.retired());
        QVERIFY(owner.isVisible());
    }

    void lookupIsScopedAndFresh()
    {
        QQuickWindow owner;
        owner.resize(400, 300);
        owner.show();
        QVERIFY(QTest::qWaitForWindowExposed(&owner));
        QQuickWindow other;
        QQuickItem content(owner.contentItem());
        content.setSize({100, 80});
        SurfacePopup old(&owner);
        old.contentItem = &content;
        old.opened = false;
        SurfacePopup current(&owner);
        current.contentItem = &content;
        const auto find = [&] { return QuickDialogSurface::find(&owner, "SurfacePopup"); };
        QCOMPARE(find().popup.data(), &current);
        QVERIFY(!QuickDialogSurface::find(&other, "SurfacePopup").shown());
        QVERIFY(!QuickDialogSurface::find(&owner, "UnrelatedPopup").shown());
        QVERIFY(!QuickDialogSurface::find(nullptr, "SurfacePopup").shown());
        old.opened = true;
        QVERIFY(!find().shown()); // Two visible candidates cannot identify the request.
        old.opened = false;
        const auto first = find();
        current.opened = false;
        current.visible = false;
        content.setVisible(false);
        QVERIFY(first.retired());
        QVERIFY(!find().shown()); // The old hidden surface is not the repeated request.
    }
};

QTEST_MAIN(TestQuickDialogSurface)
#include "tst_quickdialogsurface.moc"
