// SPDX-License-Identifier: GPL-3.0-only
// Tests that each open screen keeps its own undo history, as the tab strip needs.
#include <QtTest>
#include <QUndoGroup>

#include "core/Commands.h"
#include "core/Document.h"
#include "core/Session.h"

class UndoTest : public QObject {
    Q_OBJECT
private slots:
    void historySurvivesATabSwitch()
    {
        Document a, b;
        a.reset(new Node("mui"), DeviceSettings());
        b.reset(new Node("mui"), DeviceSettings());
        a.markSaved();
        b.markSaved();
        QUndoGroup group;
        group.addStack(a.undo());
        group.addStack(b.undo());

        // Two edits in screen a, and one in screen b.
        group.setActiveStack(a.undo());
        Edit::add(&a, a.root(), "label", QPoint(0, 0));
        Edit::add(&a, a.root(), "button", QPoint(10, 10));
        group.setActiveStack(b.undo());
        Edit::add(&b, b.root(), "slider", QPoint(0, 0));
        QCOMPARE(a.root()->children.size(), size_t(2));
        QCOMPARE(b.root()->children.size(), size_t(1));

        // Undo in a, switch to b and back, and undo in a again.
        group.setActiveStack(a.undo());
        group.undo();
        QCOMPARE(a.root()->children.size(), size_t(1));
        group.setActiveStack(b.undo());
        QVERIFY(group.canUndo());
        group.setActiveStack(a.undo());
        group.undo();
        QCOMPARE(a.root()->children.size(), size_t(0));
        QVERIFY(!group.canUndo());
        QVERIFY(group.canRedo());

        // Screen b kept its edit, and its history.
        QCOMPARE(b.root()->children.size(), size_t(1));
        group.setActiveStack(b.undo());
        group.undo();
        QCOMPARE(b.root()->children.size(), size_t(0));
    }

    void sessionFollowsTheShownDocument()
    {
        Project project;
        Document a, b;
        a.reset(new Node("mui"), DeviceSettings());
        b.reset(new Node("mui"), DeviceSettings());
        Session session(&a, &project);
        int changed = 0;
        connect(&session, &Session::changed, [&] { ++changed; });
        Edit::add(&a, a.root(), "label", QPoint(0, 0));
        QVERIFY(changed > 0);
        const int before = changed;
        Edit::add(&b, b.root(), "label", QPoint(0, 0));       // not shown, so no signal
        QCOMPARE(changed, before);
        session.setDocument(&b);
        QCOMPARE(session.doc(), &b);
        QVERIFY(changed > before);
        const int after = changed;
        Edit::add(&b, b.root(), "button", QPoint(0, 0));
        QVERIFY(changed > after);
    }
};

QTEST_APPLESS_MAIN(UndoTest)
#include "test_undo.moc"
