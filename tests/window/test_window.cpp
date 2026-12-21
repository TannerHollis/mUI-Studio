// SPDX-License-Identifier: GPL-3.0-only
#include <QDialogButtonBox>
#include <QShortcut>
#include <QClipboard>
// Drives the real main window, with its tab bar and its dialogs, through the
// things that a person does with several screens open.
//
// The test is a friend of the window, because the window has
// no other way to say what it holds.
#include <QtTest>
#include <QDockWidget>
#include <QStatusBar>
#include <QSettings>
#include <QScreen>
#include <QCompleter>
#include <QStringListModel>
#include <QTreeWidget>
#include <QTableWidget>
#include <QComboBox>
#include <QStandardPaths>
#include <QApplication>
#include <QAbstractButton>
#include <QMessageBox>
#include <QTabBar>
#include <QLayout>
#include <QCheckBox>
#include <QPlainTextEdit>
#include <QListWidget>
#include "ui/ListEditor.h"
#include <QMenu>
#include <QMenuBar>
#include <QToolBar>
#include <QToolButton>
#include <QRegularExpression>
#include <QWheelEvent>
#include <QTimer>
#include <QUndoGroup>
#include <QHash>
#include <QComboBox>
#include <QHelpEvent>
#include <QLineEdit>
#include <QSpinBox>
#include <QLabel>
#include <QMainWindow>
#ifdef Q_OS_WIN
#define NOMINMAX
#include <windows.h>
#endif
#include <QMimeData>
#include <QDropEvent>
#include <QInputDialog>
#include <cmath>
#include <functional>
#include <QHelpEvent>
#include <QLineEdit>
#include <QSpinBox>
#include <QLabel>
#include <QPushButton>
#include <QTextBlock>
#include <QTextLayout>
#include <QSignalSpy>
#include <QUndoStack>

#include "core/EventTester.h"
#include "ui/EventTestDialog.h"
#include "ui/Toolbox.h"
#include "core/Commands.h"
#include "core/Exporter.h"
#include "render/Renderer.h"
#include "core/Document.h"
#include "core/Project.h"
#include "core/Session.h"
#include "core/StaticExporter.h"
#include "core/XmlIO.h"


#include "ui/DesignCanvas.h"
#include "ui/ProjectDialogs.h"
#include "ui/MainWindow.h"
#include "ui/PropertyGrid.h"
#include "ui/Theme.h"
#include "ui/ScriptAssist.h"
#include "ui/ScriptEdit.h"
#include "ui/ScriptFindBar.h"
#include "ui/ScriptPanel.h"
#include "ui/StylePanel.h"
#include "ui/AppIcon.h"
#include "core/Schema.h"
#include "ui/ThemeManager.h"
#include "ui/ProjectExplorer.h"
#include <QStackedWidget>
#include <QScrollArea>
#include "core/ScriptStarter.h"
#include "core/TargetProfile.h"
#include "ui/SharedScriptPage.h"
#include "ui/ScriptPanel.h"


namespace {

const char kScreen[] = "<?mui-studio width=\"320\" height=\"240\" format=\"rgb565\"?>\n<mui>\n  <label id=\"x\" x=\"0\" y=\"0\" text=\"hi\"/>\n</mui>\n";

int elements(const Node *n)
{
    int c = 0;
    for (const auto &k : n->children) c += k->isElement() ? 1 : 0;
    return c;
}

}  // namespace

class WindowTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QApplication::setOrganizationName("mui-studio-test");
        QApplication::setApplicationName("window-test");
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));     // the tests read numbers such as 1,048,576
        connect(&m_poll, &QTimer::timeout, this, [this] { pollDialogs(); });
        m_poll.start(5);
    }

    void init()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        for (const char *n : { "a", "b", "c" }) {
            QFile f(path(QString("%1.screen").arg(n)));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(kScreen);
        }
        Project p;
        p.create(m_dir->filePath("demo.muiproj"), "demo");
        p.screens = { "a.screen", "b.screen", "c.screen" };
        QString err;
        QVERIFY2(p.inlineScreenFiles(&err), qPrintable(err));      // the screens are named a, b, and c
        QVERIFY2(p.save(&err), qPrintable(err));
        m_win = std::make_unique<MainWindow>();
        m_win->show();
        QVERIFY(m_win->openProjectFile(p.path()));
        m_win->openScreen("b");
        m_win->openScreen("c");
        m_answers.clear();
        m_asked = m_unexpected = 0;
        m_poll.start(5);                // a test that stopped it may have failed before it started it again
    }

    // Opening a project shows its first screen in one tab, so that anything that needs the shown screen has one.
    void openingAProjectOpensItsFirstScreen()
    {
        MainWindow w;
        w.show();
        QVERIFY(w.openProjectFile(m_dir->filePath("demo.muiproj")));
        QCOMPARE(w.m_tabs->count(), 1);
        QCOMPARE(w.m_doc->path(), QString("a"));
        QCOMPARE(w.m_tabs->tabData(0).toString(), QString("a"));
        for (Document *d : w.m_docs) d->markSaved();
    }

    // What you arrange stays: a saved layout comes back in the next window, and "Reset Layout" puts the panes where they start.
    void aSavedLayoutIsRestoredAndCanBeReset()
    {
        QSettings().clear();
        auto *outline = m_win->findChild<QDockWidget *>("outline");
        QVERIFY(outline && !outline->isHidden());
        outline->hide();
        m_win->findChild<QDockWidget *>("styles")->show();
        m_win->saveLayout();
        {
            MainWindow again;
            again.show();
            QVERIFY(again.findChild<QDockWidget *>("outline")->isHidden());
            QVERIFY(!again.findChild<QDockWidget *>("styles")->isHidden());
            again.aResetLayout->trigger();
            QVERIFY(!again.findChild<QDockWidget *>("outline")->isHidden());
            QVERIFY(again.findChild<QDockWidget *>("styles")->isHidden());
            QVERIFY(!again.findChild<QDockWidget *>("script"));          // scripts are tabs now
            QVERIFY(!QSettings().contains("state"));
            // The right column is mostly Properties.
            QTRY_VERIFY(again.findChild<QDockWidget *>("properties")->height() > again.findChild<QDockWidget *>("outline")->height());
        }
        QSettings().clear();
    }

    // Opening a project with a name that the exporter refuses says so in Build Output, and the project still opens.
    void openingAProjectWithABadNameReportsIt()
    {
        QFile f(m_dir->filePath("bad.muiproj"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("<muiproj name=\"Bad\" output=\"build\">\n"
                "  <display width=\"320\" height=\"240\" format=\"rgb565\"/>\n"
                "  <memory name=\"qspi\" kind=\"external\" base=\"0x90000000\" size=\"1048576\" align=\"16\"/>\n"
                "  <screen src=\"a.screen\"/>\n"
                "  <resource name=\"my-font\" kind=\"font\" src=\"font.ttf\" memory=\"qspi\" size=\"12\" bpp=\"4\"/>\n"
                "</muiproj>\n");
        f.close();
        MainWindow w;
        w.show();
        QVERIFY(w.openProjectFile(m_dir->filePath("bad.muiproj")));
        QVERIFY(!w.m_buildDock->isHidden());
        QVERIFY(w.statusBar()->currentMessage().contains("problem"));
        QCOMPARE(w.m_tabs->count(), 1);
        for (Document *d : w.m_docs) d->markSaved();
    }

    void cleanup()
    {
        m_answers.clear();
        // Discard whatever is left, so that the window closes without a question.
        for (Document *d : m_win->m_docs) d->markSaved();
        QString e;
        m_win->m_project.save(&e);
        m_win.reset();
        m_dir.reset();
    }

    // ---- edit in one screen, switch, undo

    void editSwitchAndUndo()
    {
        QCOMPARE(m_win->m_tabs->count(), 3);
        select("a");
        Edit::add(m_win->m_doc, m_win->m_doc->root(), "label", QPoint(5, 5));
        QCOMPARE(elements(m_win->m_doc->root()), 2);
        QVERIFY(m_win->m_tabs->tabText(m_win->tabFor("a")).contains(QStringLiteral("●")));

        select("b");
        QVERIFY(!m_win->m_tabs->tabText(m_win->tabFor("b")).contains(QStringLiteral("●")));
        QVERIFY(!m_win->aUndo->isEnabled());               // b has nothing to undo
        Edit::add(m_win->m_doc, m_win->m_doc->root(), "button", QPoint(5, 5));

        select("a");
        QVERIFY(m_win->aUndo->isEnabled());
        m_win->aUndo->trigger();
        QCOMPARE(elements(m_win->m_doc->root()), 1);
        QVERIFY(!m_win->m_tabs->tabText(m_win->tabFor("a")).contains(QStringLiteral("●")));
        QCOMPARE(elements(m_win->m_docs["b"]->root()), 2);   // b kept its edit
        QVERIFY(!m_win->aUndo->isEnabled());
        QVERIFY(m_win->aRedo->isEnabled());
    }

    // ---- reorder

    void reorderKeepsDocumentsApart()
    {
        select("a");
        Edit::add(m_win->m_doc, m_win->m_doc->root(), "label", QPoint(5, 5));
        m_win->m_tabs->moveTab(0, 2);                       // b, c, a
        QCOMPARE(m_win->m_tabs->tabData(0).toString(), QString("b"));
        QCOMPARE(m_win->m_tabs->tabData(2).toString(), QString("a"));
        QCOMPARE(m_win->m_screen, QString("a"));        // the shown screen didn't change
        QCOMPARE(elements(m_win->m_doc->root()), 2);

        m_win->m_tabs->setCurrentIndex(0);
        QCOMPARE(m_win->m_screen, QString("b"));
        QCOMPARE(elements(m_win->m_doc->root()), 1);
        m_win->closeTab(0);                                  // closes b, and not a
        QCOMPARE(m_win->m_tabs->count(), 2);
        QVERIFY(m_win->tabFor("b") < 0);
        QVERIFY(m_win->m_docs.contains("a"));
        QVERIFY(m_win->m_docs["a"]->isModified());
    }

    void reorderByDragging()
    {
        QTabBar *bar = m_win->m_tabs;
        QCOMPARE(bar->tabData(0).toString(), QString("a"));
        const QPoint from = bar->tabRect(0).center();
        const QPoint to = bar->tabRect(2).center() + QPoint(10, 0);
        QTest::mousePress(bar, Qt::LeftButton, {}, from);
        for (int i = 1; i <= 10; ++i) QTest::mouseMove(bar, from + (to - from) * i / 10);
        QTest::mouseRelease(bar, Qt::LeftButton, {}, to);
        QCOMPARE(bar->tabData(2).toString(), QString("a"));
        // Each tab still names its own document.
        for (int i = 0; i < 3; ++i) {
            bar->setCurrentIndex(i);
            QCOMPARE(m_win->m_screen, bar->tabData(i).toString());
            QCOMPARE(m_win->m_doc, m_win->m_docs.value(m_win->m_screen));
        }
    }

    // ---- close a tab that has changes

    void closingATabKeepsItsChanges()
    {
        select("b");
        Edit::add(m_win->m_doc, m_win->m_doc->root(), "label", QPoint(5, 5));
        select("c");
        m_win->closeTab(m_win->tabFor("b"));                    // a tab that isn't shown
        QCOMPARE(m_asked, 0);
        QVERIFY(m_win->tabFor("b") < 0);
        QCOMPARE(m_win->m_screen, QString("c"));
        QVERIFY(m_win->windowTitle().contains("*"));
        QCOMPARE(onDisk("b"), 1);                               // nothing is written until you save
        m_win->openScreen("b");
        QCOMPARE(elements(m_win->m_doc->root()), 2);
        QVERIFY(m_win->aUndo->isEnabled());                     // with its history
        QVERIFY(m_win->save());
        QCOMPARE(onDisk("b"), 2);
        QVERIFY(!m_win->windowTitle().contains("*"));
    }

    // Removing, renaming, and duplicating a screen are edits of the project. None of them loses what a screen holds.
    void screensAreRemovedRenamedAndDuplicatedWithUndo()
    {
        select("b");
        Edit::add(m_win->m_doc, m_win->m_doc->root(), "label", QPoint(5, 5));
        emit m_win->m_explorer->removeScreen("b");
        QCOMPARE(m_asked, 0);
        QCOMPARE(m_win->m_project.screens, QStringList({ "a", "c" }));
        QVERIFY(m_win->tabFor("b") < 0);
        QVERIFY(QFile::exists(path("b.screen")));                  // files of an older project stay
        m_win->m_project.undo()->undo();
        QCOMPARE(m_win->m_project.screens, QStringList({ "a", "b", "c" }));
        m_win->openScreen("b");
        QCOMPARE(elements(m_win->m_doc->root()), 2);

        Edit::setAttr(m_win->m_doc, m_win->m_doc->root()->children[0], "goto", QString("c"));
        QVERIFY(m_win->renameScreen("c", "settings"));
        QCOMPARE(m_win->m_project.screens, QStringList({ "a", "b", "settings" }));
        QCOMPARE(m_win->m_doc->root()->children[0]->attr("goto"), QString("settings"));
        QCOMPARE(m_win->m_tabs->tabText(m_win->tabFor("settings")), QString("settings"));
        Edit::add(m_win->m_doc, m_win->m_doc->root(), "label", QPoint(25, 25));
        m_win->m_project.undo()->undo();
        QCOMPARE(m_win->m_project.screens, QStringList({ "a", "b", "c" }));
        QCOMPARE(m_win->m_doc->root()->children[0]->attr("goto"), QString("c"));
        QCOMPARE(elements(m_win->m_doc->root()), 3);            // the later edit stays

        const QString copy = m_win->duplicateScreen("b");
        QCOMPARE(copy, QString("b2"));
        QCOMPARE(m_win->m_project.screens, QStringList({ "a", "b", "b2", "c" }));
        QCOMPARE(elements(m_win->m_doc->root()), 3);
        Edit::add(m_win->m_doc, m_win->m_doc->root(), "label", QPoint(45, 45));
        m_win->m_project.undo()->undo();                        // the copy goes, and comes back with the later edit
        QCOMPARE(m_win->m_project.screens, QStringList({ "a", "b", "c" }));
        m_win->m_project.undo()->redo();
        m_win->openScreen("b2");
        QCOMPARE(elements(m_win->m_doc->root()), 4);

        answer({ QMessageBox::Ok, QMessageBox::Ok });
        QVERIFY(!m_win->renameScreen("a", "B"));                // taken, without regard to case
        QVERIFY(!m_win->renameScreen("a", "my.screen"));
        QCOMPARE(m_unexpected, 0);
    }

    // The project file holds the screens. A project that listed a file for each opens, and is saved in one file.
    void theProjectFileHoldsItsScreens()
    {
        select("a");
        const QString code = "func f() {\n    # two  spaces <&>\n}\n";
        loadForProperties(("<mui><button id='a'/><script><![CDATA[" + code + "]]></script></mui>").toUtf8());
        QVERIFY(m_win->save());
        QFile f(m_dir->filePath("demo.muiproj"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray saved = f.readAll();
        QVERIFY(saved.contains("<screen name=\"a\">"));
        QVERIFY(!saved.contains(".screen"));
        QCOMPARE(onDisk("c"), 1);
        QVERIFY(QFile::exists(path("a.screen")));
        QVERIFY(m_win->openProjectFile(m_dir->filePath("demo.muiproj")));
        QVERIFY(!m_win->m_project.isModified());
        std::function<const Node *(const Node *)> find = [&](const Node *n) -> const Node * {
            if (n->tag == "script") return n;
            for (const Node *c : n->children)
                if (const Node *s = find(c)) return s;
            return nullptr;
        };
        const Node *again = find(m_win->m_doc->root());
        QVERIFY(again);
        QCOMPARE(again->text, code);
    }

    void theLastTabAndTheLastScreenStay()
    {
        for (int i = m_win->m_tabs->count() - 1; i >= 0; --i) m_win->closeTab(i);
        QCOMPARE(m_win->m_tabs->count(), 1);
        QVERIFY(!m_win->m_tabs->tabsClosable());
        QVERIFY(m_win->m_project.screens.contains(m_win->m_screen));
        // Removing the shown screen shows another one, and the last screen can't be removed.
        for (const char *n : { "a", "b", "c" }) emit m_win->m_explorer->removeScreen(n);
        QCOMPARE(m_win->m_project.screens, QStringList({ "c" }));
        QCOMPARE(m_win->m_screen, QString("c"));
        QCOMPARE(m_win->m_tabs->count(), 1);
        m_win->m_project.undo()->setClean();
        QVERIFY(m_win->saveProject());
    }

    // ---- remove a screen from the project

    // ---- drag each new tag onto the canvas, edit it, save, reopen, and export

    void newTagsSurviveDroppingEditingSavingAndExporting()
    {
        select("a");
        Document *doc = m_win->m_doc;
        m_win->m_canvas->renderNow();

        // The device point (x, y) as a point in the canvas widget.
        auto widgetPoint = [&](int x, int y) {
            DesignCanvas *c = m_win->m_canvas;
            QCoreApplication::processEvents();
            c->renderNow();
            for (int wy = 0; wy < c->height(); ++wy)
                for (int wx = 0; wx < c->width(); ++wx)
                    if (c->toDevice(QPoint(wx, wy)) == QPoint(x, y)) return QPoint(wx, wy);
            return QPoint(-1, -1);
        };
        auto drop = [&](const char *tag, int x, int y) {
            const QPoint p = widgetPoint(x, y);
            QVERIFY2(p.x() >= 0, "the point isn't on the canvas");
            QMimeData mime;
            mime.setData("application/x-mui-tag", tag);
            QDropEvent ev(QPointF(p), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
            m_win->m_canvas->dropEvent(&ev);
            m_win->m_canvas->renderNow();
        };

        drop("tabview", 8, 8);
        Node *tabs = m_win->m_session.selected();
        QVERIFY(tabs && tabs->tag == "tabview");
        QCOMPARE(tabs->children.size(), 2);

        // A drop inside the tab view lands in the page that shows.
        drop("label", 40, 60);
        Node *label = m_win->m_session.selected();
        QVERIFY(label && label->tag == "label");
        QCOMPARE(label->parent, tabs->children[0]);

        // Once the second tab is selected, a drop lands in the second page.
        Edit::setAttr(doc, tabs, "selected", QString("1"));
        m_win->m_canvas->renderNow();
        drop("toggle", 40, 60);
        Node *toggle = m_win->m_session.selected();
        QVERIFY(toggle && toggle->tag == "toggle");
        QCOMPARE(toggle->parent, tabs->children[1]);

        drop("keyboard", 8, 150);
        Node *keys = m_win->m_session.selected();
        QVERIFY(keys && keys->tag == "keyboard");
        drop("dialog", 100, 100);
        Node *dialog = m_win->m_session.selected();
        QVERIFY(dialog && dialog->tag == "dialog" && !dialog->has("x"));

        // Edit one property of each.
        Edit::setAttr(doc, tabs->children[1], "title", QString("Settings"));
        Edit::setAttr(doc, keys, "w", QString("300"));
        Edit::setAttr(doc, dialog, "title", QString("Save?"));
        Edit::setAttr(doc, dialog, "buttons", QString("Cancel,Save"));
        m_win->m_canvas->renderNow();
        QVERIFY(m_win->m_canvas->m_render.problems.isEmpty());
        QVERIFY(m_win->m_canvas->m_render.rects.contains(dialog->uid));     // the open dialog is on the canvas

        // Save, and read the file again.
        QVERIFY(m_win->save());
        Project saved;
        QString err;
        QVERIFY2(saved.load(m_dir->filePath("demo.muiproj"), &err), qPrintable(err));
        const XmlResult again = XmlIO::parse(saved.screenText.value("a"));
        QVERIFY(again.ok());
        std::function<QStringList(const Node *)> shape = [&](const Node *n) {
            QStringList out;
            for (const Node *c : n->children)
                if (c->isElement()) out << c->tag + "[" + c->attr("title") + c->attr("selected") + c->attr("buttons") + "](" + shape(c).join(",") + ")";
            return out;
        };
        QCOMPARE(shape(again.root.get()), shape(doc->root()));
        QVERIFY(shape(again.root.get()).join(",").contains("tab[Settings]"));

        // Export once. Without a project font the export may say so, but not about these tags.
        StaticExportOptions options;
        options.exportAssets = false;
        const StaticExportReport rep = StaticExporter::run(m_win->m_project, options);
        for (const QString &e : rep.errors) QVERIFY2(!e.contains("isn't supported"), qPrintable(e));
        QVERIFY2(rep.ok, qPrintable(rep.errors.join("\n")));
        QFile ui(rep.outputDir + "/ui.c");
        QVERIFY(ui.open(QIODevice::ReadOnly));
        const QString code = QString::fromUtf8(ui.readAll());
        QVERIFY(code.contains("mui_tabview_create") && code.contains("mui_tabview_add"));
        QVERIFY(code.contains("mui_keyboard_create") && code.contains("mui_dialog_create"));
        QVERIFY(code.contains("mui_tabview_select"));
    }

    // ---- the theme

    void themeSwitchesAtRunTime()
    {
        ThemeManager &tm = ThemeManager::instance();
        QSignalSpy changed(&tm, &ThemeManager::themeChanged);

        tm.setMode(Theme::Mode::Dark);
        const ThemeColors dark = tm.colors();
        QVERIFY(dark.dark);
        QCOMPARE(QApplication::palette().color(QPalette::Window), dark.window);
        QCOMPARE(Theme::load(), Theme::Mode::Dark);                  // it is remembered

        tm.setMode(Theme::Mode::Light);
        const ThemeColors light = tm.colors();
        QVERIFY(!light.dark);
        QCOMPARE(changed.count(), 2);
        QCOMPARE(QApplication::palette().color(QPalette::Window), light.window);
        QVERIFY(light.window != dark.window && light.syntaxKeyword != dark.syntaxKeyword);
        QCOMPARE(Theme::load(), Theme::Mode::Light);

        // A run-only choice doesn't overwrite what the user chose.
        tm.setMode(Theme::Mode::Dark, false);
        QCOMPARE(Theme::load(), Theme::Mode::Light);
        QCOMPARE(tm.mode(), Theme::Mode::Dark);

        // The window follows: its toolbar icons are painted again in the new text color.
        tm.setMode(Theme::Mode::Light);
        QCOMPARE(m_win->aSave->icon().pixmap(16).toImage().pixelColor(8, 8).isValid(), true);
    }

    void everyThemeColorIsSetAndReadable()
    {
        auto luminance = [](const QColor &c) {
            auto f = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
            return 0.2126 * f(c.redF()) + 0.7152 * f(c.greenF()) + 0.0722 * f(c.blueF());
        };
        auto contrast = [&](const QColor &a, const QColor &b) {
            const double la = luminance(a), lb = luminance(b);
            return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
        };
        for (Theme::Mode mode : { Theme::Mode::Dark, Theme::Mode::Light, Theme::Mode::MuiDark, Theme::Mode::MuiLight }) {
            ThemeManager::instance().setMode(mode, false);
            const ThemeColors &c = ThemeManager::instance().colors();
            const QList<std::pair<const char *, QColor>> onEditor = {
                { "text", c.text }, { "keyword", c.syntaxKeyword }, { "builtin", c.syntaxBuiltin }, { "string", c.syntaxString },
                { "number", c.syntaxNumber }, { "comment", c.syntaxComment }, { "element", c.syntaxElement },
                { "member", c.syntaxMember }, { "error", c.error } };
            for (const auto &p : onEditor) {
                QVERIFY2(p.second.isValid(), p.first);
                QVERIFY2(contrast(p.second, c.editor) >= 3.0, qPrintable(QStringLiteral("%1 on the editor in %2 mode: %3")
                             .arg(p.first, c.dark ? "dark" : "light").arg(contrast(p.second, c.editor))));
            }
            QVERIFY(contrast(c.gutterText, c.gutter) >= 3.0);
            for (const QColor &q : { c.warning, c.success, c.currentLine, c.matchingBracket, c.errorUnderline, c.gutter })
                QVERIFY(q.isValid());
        }
    }

    // ---- the script editor

    void editorKeys()
    {
        ScriptEdit edit;
        edit.show();
        // Typing an opening bracket writes the pair, and typing the closing one steps over it.
        QTest::keyClicks(&edit, "func f(a, b) {");
        QCOMPARE(edit.toPlainText(), QString("func f(a, b) {}"));
        // Return between braces opens an indented line, and puts the brace on its own line.
        QTest::keyClick(&edit, Qt::Key_Return);
        QCOMPARE(edit.toPlainText(), QString("func f(a, b) {\n    \n}"));
        QCOMPARE(edit.textCursor().blockNumber(), 1);
        QCOMPARE(edit.textCursor().positionInBlock(), 4);
        // The next line keeps the indent.
        QTest::keyClicks(&edit, "x = 1");
        QTest::keyClick(&edit, Qt::Key_Return);
        QCOMPARE(edit.textCursor().positionInBlock(), 4);
        // Backspace in the indent goes back one level.
        QTest::keyClick(&edit, Qt::Key_Backspace);
        QCOMPARE(edit.textCursor().positionInBlock(), 0);
        // A closing brace at the start of a line stays at its level.
        QTest::keyClick(&edit, Qt::Key_Tab);
        QTest::keyClicks(&edit, "}");
        QVERIFY(edit.toPlainText().contains("x = 1\n}"));

        // A quote pairs, and steps over its closing quote. A quote after a letter doesn't pair.
        edit.clear();
        QTest::keyClicks(&edit, "print \"hi\"");
        QCOMPARE(edit.toPlainText(), QString("print \"hi\""));
        edit.clear();
        QTest::keyClicks(&edit, "don't");
        QCOMPARE(edit.toPlainText(), QString("don't"));

        // An empty pair goes with one Backspace.
        edit.clear();
        QTest::keyClicks(&edit, "(");
        QCOMPARE(edit.toPlainText(), QString("()"));
        QTest::keyClick(&edit, Qt::Key_Backspace);
        QCOMPARE(edit.toPlainText(), QString());

        // Tab on a selection indents each line, and Shift+Tab takes one level back.
        edit.setPlainText("a\nb\nc");
        edit.selectAll();
        QTest::keyClick(&edit, Qt::Key_Tab);
        QCOMPARE(edit.toPlainText(), QString("    a\n    b\n    c"));
        QTest::keyClick(&edit, Qt::Key_Backtab);
        QCOMPARE(edit.toPlainText(), QString("a\nb\nc"));

        // Typing a bracket with a selection wraps it.
        QTextCursor c = edit.textCursor();
        c.setPosition(0);
        c.setPosition(1, QTextCursor::KeepAnchor);
        edit.setTextCursor(c);
        QTest::keyClicks(&edit, "(");
        QCOMPARE(edit.toPlainText(), QString("(a)\nb\nc"));
    }

    void editorColorsTheScript()
    {
        ScriptEdit edit;
        edit.setIds({ "bar" });
        edit.setPlainText("int n = 1;\nvoid f() { bar->hidden = false; }");
        QTextLayout *layout = edit.document()->firstBlock().layout();
        const auto formats = layout->formats();
        QVERIFY(!formats.isEmpty());
        QCOMPARE(formats[0].start, 0);
        QCOMPARE(formats[0].length, 3);              // `var`
        QCOMPARE(formats[0].format.foreground().color(), ThemeManager::instance().colors().syntaxKeyword);
        // The colors follow the theme.
        ThemeManager::instance().setMode(Theme::Mode::Dark, false);
        const QColor dark = edit.document()->firstBlock().layout()->formats()[0].format.foreground().color();
        ThemeManager::instance().setMode(Theme::Mode::Light, false);
        QVERIFY(edit.document()->firstBlock().layout()->formats()[0].format.foreground().color() != dark);
    }

    // The names of the scripts under the first screen in the Project Explorer.
    QStringList scriptRows()
    {
        m_win->m_explorer->rebuild();
        QTreeWidgetItem *screen = m_win->m_explorer->screenItem(m_win->m_screen);
        QStringList out;
        for (int i = 0; screen && i < screen->childCount(); ++i) out << screen->child(i)->text(0);
        return out;
    }

    QStringList tabTexts()
    {
        QStringList out;
        for (int i = 0; i < m_win->m_tabs->count(); ++i) out << m_win->m_tabs->tabText(i);
        return out;
    }

    // Scripts are tabs in the strip of the screens, and the Script dock is gone.
    void aScriptOpensAsATabNextToItsScreen()
    {
        const QString screen = m_win->m_screen;
        QVERIFY(!m_win->findChild<QDockWidget *>("script"));
        const int before = m_win->m_tabs->count();
        QCOMPARE(m_win->m_center->currentWidget(), m_win->m_scroll);
        emit m_win->m_explorer->addScript(screen);
        QCOMPARE(m_win->m_tabs->count(), before + 1);
        QCOMPARE(m_win->m_center->currentWidget(), static_cast<QWidget *>(m_win->m_scriptPanel));
        const int at = m_win->m_tabs->currentIndex();
        QVERIFY(m_win->m_tabs->tabData(at).toString().startsWith("script|"));
        QVERIFY2(m_win->m_tabs->tabText(at).startsWith("{ } script1"), qPrintable(m_win->m_tabs->tabText(at)));
        QCOMPARE(at, m_win->tabFor(screen) + 1);                      // next to its screen
        // Opening it again shows the same tab.
        emit m_win->m_explorer->scriptActivated(screen, 0);
        QCOMPARE(m_win->m_tabs->count(), before + 1);
        // F4 goes to the screen and back.
        m_win->aSwitchScript->trigger();
        QCOMPARE(m_win->m_tabs->currentIndex(), m_win->tabFor(screen));
        QCOMPARE(m_win->m_center->currentWidget(), m_win->m_scroll);
        m_win->aSwitchScript->trigger();
        QCOMPARE(m_win->m_tabs->currentIndex(), at);
        QCOMPARE(m_win->m_center->currentWidget(), static_cast<QWidget *>(m_win->m_scriptPanel));
        // A typed change marks the tab, as it marks the screen's.
        m_win->m_scriptPanel->editor()->setPlainText("int n = 1;\n");
        QVERIFY2(m_win->m_tabs->tabText(at).endsWith("●"), qPrintable(m_win->m_tabs->tabText(at)));
        // Renaming changes the tab. Closing it keeps the script.
        m_win->renameScript(screen, 0, "alarms");
        QVERIFY2(m_win->m_tabs->tabText(m_win->m_tabs->currentIndex()).startsWith("{ } alarms"), qPrintable(tabTexts().join("|")));
        m_win->closeTab(m_win->m_tabs->currentIndex());
        QCOMPARE(m_win->m_tabs->count(), before);
        QCOMPARE(m_win->scriptsOf(screen).size(), 1);
        QCOMPARE(m_win->m_center->currentWidget(), m_win->m_scroll);
        // Removing the script closes its tab, and undo brings the script back.
        emit m_win->m_explorer->scriptActivated(screen, 0);
        QCOMPARE(m_win->m_tabs->count(), before + 1);
        emit m_win->m_explorer->removeScript(screen, 0);
        QCOMPARE(m_win->m_tabs->count(), before);
        QCOMPARE(m_win->m_center->currentWidget(), m_win->m_scroll);
        m_win->m_undoGroup.undo();
        QCOMPARE(m_win->scriptsOf(screen).size(), 1);
        // F4 on a screen opens its script.
        m_win->aSwitchScript->trigger();
        QCOMPARE(m_win->m_tabs->count(), before + 1);
        // On a screen without a script, F4 adds one.
        m_win->closeTab(m_win->m_tabs->currentIndex());
        emit m_win->m_explorer->removeScript(screen, 0);
        QCOMPARE(m_win->scriptsOf(screen).size(), 0);
        m_win->aSwitchScript->trigger();
        QCOMPARE(m_win->scriptsOf(screen).size(), 1);
        QCOMPARE(m_win->m_tabs->count(), before + 1);
    }

    // A saved place that is too small, too big, or off every screen is not used. A good one is.
    void aBogusSavedPlaceFallsBackAndAGoodOneIsRestored()
    {
        const QList<QRect> one{ QRect(0, 0, 1920, 1040) };
        const QList<QRect> two{ QRect(0, 0, 1920, 1040), QRect(1920, 0, 1600, 900) };
        const QRect centered(191, 103, 1536, 832);
        QCOMPARE(chrome::Window::sanePlace(QRect(100, 100, 1200, 700), one), QRect(100, 100, 1200, 700));
        QCOMPARE(chrome::Window::sanePlace(QRect(2000, 50, 1000, 600), two), QRect(2000, 50, 1000, 600));   // on the second screen
        QCOMPARE(chrome::Window::sanePlace(QRect(100, 100, 2000, 150), one), centered);                      // the very short bar
        QCOMPARE(chrome::Window::sanePlace(QRect(100, 100, 300, 900), one), centered);                       // too narrow
        QCOMPARE(chrome::Window::sanePlace(QRect(-5000, 100, 1200, 700), one), centered);                    // off every screen
        QCOMPARE(chrome::Window::sanePlace(QRect(0, 3000, 1200, 700), one), centered);
        QCOMPARE(chrome::Window::sanePlace(QRect(0, 0, 5000, 4000), one), centered);                        // bigger than the screen
        QCOMPARE(chrome::Window::sanePlace(QRect(), one), centered);
        // The real window: a saved place of 2000x150 is not restored, and a good one is.
        QWidget bad;
        bad.setGeometry(100, 100, 2000, 150);
        MainWindow w1;
        w1.restorePlace(bad.saveGeometry());
        QVERIFY(w1.height() >= chrome::Window::kMinSize.height() && w1.width() >= chrome::Window::kMinSize.width());
        QWidget good;
        good.setGeometry(20, 20, 700, 500);
        MainWindow w2;
        w2.restorePlace(good.saveGeometry());
        // The test screen may be smaller than the window itself, and then the centered default is the answer. sanePlace()
        // above has the good case.
        QVERIFY(w2.width() >= chrome::Window::kMinSize.width());
    }

    // A new script starts with comments for its place: a screen script and a template script differ.
    void aNewScriptStartsWithCommentSections()
    {
        const QString screen = m_win->m_screen;
        emit m_win->m_explorer->addScript(screen);
        QCOMPARE(m_win->scriptsOf(screen).size(), 1);
        QVERIFY(m_win->scriptsOf(screen).first()->text.isEmpty());      // the sections are shown, not stored
        QCOMPARE(m_win->m_scriptPanel->editor()->toPlainText(), ScriptStarter::screen());
        QVERIFY(m_win->m_scriptPanel->editor()->problems().isEmpty());
        emit m_win->m_explorer->addScript(screen);                        // the second one is short
        QCOMPARE(m_win->m_scriptPanel->editor()->toPlainText(), ScriptStarter::another());
        // A template names itself.
        m_inputs = { "Card" };
        emit m_win->m_explorer->addTemplate();
        emit m_win->m_explorer->addScript(Project::templateKey("Card"));
        QVERIFY(m_win->m_scriptPanel->editor()->toPlainText().contains("Card.remove()"));
    }

    // A script that is empty shows the sections without any change to the project. A script that has text is not touched,
    // and its context menu can add the sections above the text.
    void anEmptyScriptShowsTheStarterAndAScriptWithTextDoesNot()
    {
        const QString screen = m_win->m_screen;
        emit m_win->m_explorer->addScript(screen);
        emit m_win->m_explorer->addScript(screen);
        QList<Node *> scripts = m_win->scriptsOf(screen);
        QCOMPARE(scripts.size(), 2);
        // An old project: both scripts are empty, and the project is as it was saved.
        const auto setText = [&](Node *n, const QString &text) {
            m_win->m_doc->undo()->push(new SetTextCommand(m_win->m_doc, n, text));
            m_win->m_doc->undo()->clear();
            m_win->m_doc->markSaved();
        };
        for (Node *n : scripts) setText(n, "   \n");
        ScriptEdit *edit = m_win->m_scriptPanel->editor();
        emit m_win->m_explorer->scriptActivated(screen, 0);
        QCOMPARE(edit->toPlainText(), ScriptStarter::screen());
        QVERIFY(!m_win->m_doc->isModified());
        emit m_win->m_explorer->scriptActivated(screen, 1);
        QCOMPARE(edit->toPlainText(), ScriptStarter::another());
        QVERIFY(!m_win->m_doc->isModified());
        // Typing keeps the sections, and then it is a change.
        emit m_win->m_explorer->scriptActivated(screen, 0);
        edit->moveCursor(QTextCursor::End);
        edit->insertPlainText("int n = 1;\n");
        QVERIFY(m_win->m_doc->isModified());
        QCOMPARE(m_win->scriptsOf(screen).first()->text, ScriptStarter::screen() + "int n = 1;\n");
        // A script with text is shown as it is. The context menu adds the sections above it, and Undo takes them away.
        setText(m_win->scriptsOf(screen).value(1), "int k = 2;\n");
        emit m_win->m_explorer->scriptActivated(screen, 1);
        QCOMPARE(edit->toPlainText(), QString("int k = 2;\n"));
        edit->insertStarter();
        QCOMPARE(edit->toPlainText(), ScriptStarter::another() + "\nint k = 2;\n");
        QCOMPARE(m_win->scriptsOf(screen).value(1)->text, edit->toPlainText());
        m_win->m_undoGroup.undo();
        QCOMPARE(m_win->scriptsOf(screen).value(1)->text, QString("int k = 2;\n"));
        QCOMPARE(edit->toPlainText(), QString("int k = 2;\n"));
    }

    // The global script and the board declarations are tabs too, and Save writes them.
    void theSharedScriptsAreTabsThatSaveWithTheProject()
    {
        Project &p = m_win->m_project;
        QVERIFY(p.globalScript.isEmpty());
        const int before = m_win->m_tabs->count();
        emit m_win->m_explorer->rootScriptActivated(false);
        QCOMPARE(m_win->m_tabs->count(), before + 1);
        QCOMPARE(m_win->m_center->currentWidget(), static_cast<QWidget *>(m_win->m_globalPage));
        QVERIFY(m_win->m_tabs->tabText(m_win->m_tabs->currentIndex()).startsWith("{ } Global script"));
        emit m_win->m_explorer->rootScriptActivated(false);                    // the same tab
        QCOMPARE(m_win->m_tabs->count(), before + 1);
        m_win->m_globalPage->editor()->setPlainText("int level = 3;\n");
        QVERIFY(m_win->m_tabs->tabText(m_win->m_tabs->currentIndex()).endsWith("●"));
        QVERIFY(m_win->hasUnsavedChanges());
        emit m_win->m_explorer->rootScriptActivated(true);
        QCOMPARE(m_win->m_center->currentWidget(), static_cast<QWidget *>(m_win->m_boardPage));
        QCOMPARE(m_win->m_tabs->count(), before + 2);
        // The tab closes and keeps its text. Save writes the file.
        m_win->closeTab(m_win->tabFor("shared|global"));
        QVERIFY(m_win->m_globalPage->isModified());
        QVERIFY(m_win->save());
        QCOMPARE(p.globalScript, QString("global.muis"));
        QVERIFY(QFile::exists(p.resolve("global.muis")));
        QVERIFY(!m_win->m_globalPage->isModified());
    }

    void theProjectExplorerAddsRenamesMovesAndRemovesScripts()
    {
        const QString screen = m_win->m_screen;
        QVERIFY(!screen.isEmpty());
        QCOMPARE(scriptRows(), QStringList());
        emit m_win->m_explorer->addScript(screen);
        emit m_win->m_explorer->addScript(screen);
        QCOMPARE(scriptRows(), (QStringList{ "script1", "script2" }));
        m_win->m_explorer->screenItem(screen)->child(1)->setText(0, "alarms");
        QTRY_COMPARE(scriptRows(), (QStringList{ "script1", "alarms" }));
        emit m_win->m_explorer->moveScript(screen, 1, -1);
        QCOMPARE(scriptRows(), (QStringList{ "alarms", "script1" }));
        emit m_win->m_explorer->moveScript(screen, 0, 1);
        QCOMPARE(scriptRows(), (QStringList{ "script1", "alarms" }));
        emit m_win->m_explorer->removeScript(screen, 0);
        QCOMPARE(scriptRows(), (QStringList{ "alarms" }));
        m_win->m_undoGroup.undo();                  // the screen's history, not the project's
        QCOMPARE(scriptRows(), (QStringList{ "script1", "alarms" }));
    }

    void theScriptsOfAScreenShareItsScope()
    {
        ScriptPanel *panel = m_win->findChild<ScriptPanel *>();
        const QString screen = m_win->m_screen;
        emit m_win->m_explorer->addScript(screen);
        panel->editor()->setPlainText("int helper() { return 1; }\n");
        emit m_win->m_explorer->addScript(screen);
        panel->editor()->setPlainText("int use() { return helper(); }\n");
        panel->checkNow();
        QVERIFY2(panel->editor()->problems().isEmpty(), qPrintable(panel->editor()->problemAt(1)));
        panel->editor()->setPlainText("int use() { return nothing; }\n");
        panel->checkNow();
        QCOMPARE(panel->editor()->problems().size(), 1);
        QVERIFY(!panel->editor()->problems().first().warning);
        // The compiler knows the ids on the screen.
        QString id;
        std::function<void(Node *)> walk = [&](Node *n) {
            if (id.isEmpty()) id = n->attr("id");
            for (Node *c : n->children) walk(c);
        };
        walk(m_win->m_doc->root());
        QVERIFY(!id.isEmpty());
        panel->editor()->setPlainText(QStringLiteral("void show() { %1->text = \"x\"; }\n").arg(id));
        panel->checkNow();
        QVERIFY2(panel->editor()->problems().isEmpty(), qPrintable(panel->editor()->problemAt(1)));
        // Completion offers what the other script of the screen declares.
        panel->editor()->setPlainText("int again() { return hel");
        panel->checkNow();
        QTextCursor cursor = panel->editor()->textCursor();
        cursor.movePosition(QTextCursor::End);
        panel->editor()->setTextCursor(cursor);
        panel->editor()->assist()->showCompletion(true);
        QCOMPARE(panel->editor()->assist()->listedLabels(), QStringList{ "helper" });
        panel->editor()->assist()->hideAll();
    }

    void theGlobalScriptIsKeptWithTheProject()

    {
        Project p;
        const QString path = m_dir->filePath("shared.muiproj");
        p.create(path, "shared");
        QString err;
        QVERIFY2(p.save(&err), qPrintable(err));
        {
            SharedScriptPage global(&p, SharedScriptPage::Kind::Global), board(&p, SharedScriptPage::Kind::Board);
            global.setPeer(&board);
            board.setPeer(&global);
            QVERIFY(global.save() && board.save());                 // nothing typed, so no files
            QVERIFY(p.globalScript.isEmpty());
            QVERIFY(!QFile::exists(m_dir->filePath("global.muis")));
            board.editor()->setPlainText("board int adc_read(int channel);\n");
            global.editor()->setPlainText("int level() { return adc_read(1) + nothing; }\n");
            QVERIFY(global.isModified() && board.isModified());
            global.checkNow();
            board.checkNow();
            QCOMPARE(global.editor()->problems().size(), 1);        // the board function is known
            QVERIFY(board.editor()->problems().isEmpty());
            QVERIFY(global.save() && board.save());                 // a script with a mistake is still saved
            QVERIFY(!global.isModified() && !board.isModified());
        }
        QCOMPARE(p.globalScript, QString("global.muis"));
        QCOMPARE(p.boardFile, QString("board.muis"));
        QVERIFY2(p.save(&err), qPrintable(err));
        Project again;
        QVERIFY2(again.load(path, &err), qPrintable(err));
        QCOMPARE(again.globalScript, QString("global.muis"));
        SharedScriptPage reopened(&again, SharedScriptPage::Kind::Global);
        QCOMPARE(reopened.text(), QString("int level() { return adc_read(1) + nothing; }\n"));
        QVERIFY(!reopened.isModified());
        p.undo()->undo();
        p.undo()->undo();
        QVERIFY(p.globalScript.isEmpty() && p.boardFile.isEmpty());
    }

    // A new file starts with comments that compile clean and declare nothing. A file that exists is left as it is.
    void aNewBoardFileStartsWithComments()
    {
        QTemporaryDir dir;
        Project p;
        p.create(dir.filePath("starter.muiproj"), "starter");
        SharedScriptPage board(&p, SharedScriptPage::Kind::Board), global(&p, SharedScriptPage::Kind::Global);
        board.setPeer(&global);
        global.setPeer(&board);
        QVERIFY(board.text().contains("board int adc_read(int channel);"));
        QVERIFY(board.text().contains("event void temperature_changed"));
        QVERIFY(board.text().contains("build error"));
        QVERIFY(!board.isModified() && !global.isModified());
        QVERIFY(board.save() && global.save());                      // nothing changed, so no files
        QVERIFY(!QFile::exists(dir.filePath("board.muis")) && !QFile::exists(dir.filePath("global.muis")));
        // Every line is a comment, and the compiler finds no problem and no declaration.
        for (const QString &line : board.text().split('\n'))
            QVERIFY2(line.isEmpty() || line.startsWith("//"), qPrintable(line));
        board.checkNow();
        global.checkNow();
        QVERIFY(board.editor()->problems().isEmpty() && global.editor()->problems().isEmpty());
        QVERIFY(ScriptCheck::typedNames({ { global.text() } }, board.text()).isEmpty());
        // The examples in the comments are real syntax: uncommented, they compile and declare three functions and an event.
        QString live;
        for (QString line : board.text().split('\n'))
            if (line.startsWith("//   ")) live += line.mid(5) + "\n";
        QVERIFY2(ScriptCheck::checkTyped({ { QString() } }, live).isEmpty(), qPrintable(live));
        QVERIFY(!ScriptCheck::typedNames({ { QString() } }, live).isEmpty());
        // A file that has text is never touched. One that is empty shows the starter, without being a change.
        QFile f(dir.filePath("board.muis"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("board int mine();\n");
        f.close();
        p.boardFile = "board.muis";
        SharedScriptPage again(&p, SharedScriptPage::Kind::Board);
        QCOMPARE(again.text(), QString("board int mine();\n"));
        QVERIFY(!again.isModified());
        // The context menu can add the sections above it, and Undo takes them away.
        again.editor()->insertStarter();
        QVERIFY(again.text().startsWith("// Board declarations:") && again.text().endsWith("board int mine();\n"));
        QVERIFY(again.isModified());
        again.editor()->undo();
        QCOMPARE(again.text(), QString("board int mine();\n"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();                                                   // now the file is empty
        again.reload();
        QCOMPARE(again.text(), ScriptStarter::board());
        QVERIFY(!again.isModified());
        QVERIFY(again.save());
        QCOMPARE(QFileInfo(f).size(), qint64(0));                    // showing it wrote nothing
    }

    void savingAsksBeforeItReplacesAFileThatTheProjectDoesNotName()
    {
        QTemporaryDir dir;
        QFile old(dir.filePath("global.muis"));
        QVERIFY(old.open(QIODevice::WriteOnly));
        old.write("int mine = 1;\n");
        old.close();
        Project p;
        p.create(dir.filePath("own.muiproj"), "own");
        SharedScriptPage page(&p, SharedScriptPage::Kind::Global);
        page.editor()->setPlainText("int other = 2;\n");
        answer({ QMessageBox::No });
        QVERIFY(!page.save());
        QCOMPARE(m_asked, 1);
        QVERIFY(old.open(QIODevice::ReadOnly));
        QCOMPARE(old.readAll(), QByteArray("int mine = 1;\n"));
        QVERIFY(p.globalScript.isEmpty());
    }

    void aProblemWithAColumnMarksOnlyThatPart()
    {
        ScriptEdit edit;
        edit.setPlainText("int a = nothing;");
        ScriptCheck::Problem p;
        p.column = 9;
        p.length = 7;
        edit.setProblems({ p });
        QStringList marked;
        for (const QTextEdit::ExtraSelection &s : edit.extraSelections())
            if (s.format.underlineStyle() == QTextCharFormat::WaveUnderline) marked << s.cursor.selectedText();
        QCOMPARE(marked, QStringList{ "nothing" });
    }

    void scriptProblemsAreMarkedAndSummarized()
    {
        select("a");
        ScriptPanel *panel = m_win->m_scriptPanel;
        if (!panel->script()) panel->findChild<QPushButton *>("addScript")->click();
        ScriptEdit *edit = panel->editor();
        edit->setPlainText("void f() {\n    nothing();\n    other();\n}");
        panel->checkNow();
        QVERIFY(edit->problems().size() >= 2);
        QVERIFY(edit->problemAt(2).contains("nothing"));
        QVERIFY(edit->problemAt(1).isEmpty());
        QVERIFY(!edit->extraSelections().isEmpty());
        // The title counts them, and a fixed script clears them.
        QVERIFY(panel->findChild<QLabel *>("scriptTitle")->text().contains("error"));
        edit->setPlainText("int n = 1;");
        panel->checkNow();
        QVERIFY(edit->problems().isEmpty());
        QVERIFY(!panel->findChild<QLabel *>("scriptTitle")->text().contains("error"));
        // Typing checks by itself, after a short wait.
        edit->setPlainText("void f() { nothing(); }");
        QTRY_VERIFY_WITH_TIMEOUT(!edit->problems().isEmpty(), 2000);
    }

    void completionPopupAcceptsAndHints()
    {
        ScriptEdit edit;
        edit.resize(500, 300);
        edit.show();
        ScriptIntel::Scope scope;
        scope.elements = { { "bar", "progress" } };
        edit.setScope(scope);
        ScriptAssist *assist = edit.assist();

        // Typing opens the list, with the best match first, and Tab takes it.
        QTest::keyClicks(&edit, "templ");
        QVERIFY(assist->listVisible());
        QCOMPARE(assist->listedLabels().value(0), QString("template"));
        QTest::keyClick(&edit, Qt::Key_Tab);
        QVERIFY(!assist->listVisible());
        QCOMPARE(edit.toPlainText(), QString("template()"));
        QCOMPARE(edit.textCursor().position(), 9);              // between the parentheses

        // Inside the call, the hint shows the signature with the current argument in bold.
        QVERIFY2(assist->hintText().contains("<b>&quot;Name&quot;</b>"), qPrintable(assist->hintText()));
        QTest::keyClicks(&edit, "x,");
        QVERIFY2(assist->hintText().contains("<b>element parent</b>"), qPrintable(assist->hintText()));
        // Leaving the call hides it.
        QTest::keyClick(&edit, Qt::Key_End);
        QVERIFY(assist->hintText().isEmpty());

        // A dot lists the members, the arrows move, Esc closes without changing the text.
        edit.clear();
        QTest::keyClicks(&edit, "bar.");
        QVERIFY(assist->listVisible());
        QVERIFY(assist->listedLabels().contains("value"));
        QTest::keyClick(&edit, Qt::Key_Down);
        QCOMPARE(assist->currentRow(), 1);
        QTest::keyClick(&edit, Qt::Key_Escape);
        QVERIFY(!assist->listVisible());
        QCOMPARE(edit.toPlainText(), QString("bar."));

        // Typing on narrows it, and Enter takes the item and not a new line.
        QTest::keyClicks(&edit, "val");
        QVERIFY(assist->listVisible());
        QCOMPARE(assist->listedLabels(), QStringList({ "value" }));
        QTest::keyClick(&edit, Qt::Key_Return);
        QCOMPARE(edit.toPlainText(), QString("bar.value"));

        // Ctrl+Space lists everything on an empty word. A method inserts its parentheses.
        edit.clear();
        QTest::keyClick(&edit, Qt::Key_Space, Qt::ControlModifier);
        QVERIFY(assist->listVisible());
        QVERIFY(assist->listedLabels().size() > 10);
        QTest::keyClick(&edit, Qt::Key_Escape);
        edit.clear();
        QTest::keyClicks(&edit, "bar.hid");
        QTest::keyClick(&edit, Qt::Key_Tab);
        QVERIFY(edit.toPlainText().startsWith("bar.hid"));

        // Nothing opens in a string or a comment.
        edit.clear();
        QTest::keyClicks(&edit, "// as");
        QVERIFY(!assist->listVisible());
    }

    // The completion list used with a mouse, in an editor as short as the Script dock.
    void completionListWorksWithTheMouse()
    {
        ScriptEdit edit;
        edit.resize(500, 130);
        edit.show();
        QVERIFY(QTest::qWaitForWindowExposed(&edit));
        ScriptAssist *assist = edit.assist();
        edit.setFocus();

        // Ctrl+Space lists everything. The list is a popup that is taller than this editor, and it is whole on the screen,
        // so that a click can reach every row.
        QTest::keyClick(&edit, Qt::Key_Space, Qt::ControlModifier);
        QVERIFY(assist->listVisible());
        const QRect box = assist->listGeometry();
        QVERIFY(box.height() > edit.height());
        QVERIFY2(edit.screen()->availableGeometry().contains(box), qPrintable(QString("the list is at %1,%2 %3x%4").arg(box.x()).arg(box.y()).arg(box.width()).arg(box.height())));

        // The wheel over the list scrolls the list and not the text.
        const int top = assist->firstVisibleRow();
        QWheelEvent wheel(QPointF(40, 20), QPointF(), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(assist->rowsViewport(), &wheel);
        QVERIFY(assist->firstVisibleRow() > top);
        QVERIFY(assist->listVisible());

        // A click on a row takes that row, and the editor keeps the focus.
        const QString want = assist->listedLabels().value(3);
        QTest::mouseClick(assist->rowsViewport(), Qt::LeftButton, Qt::NoModifier, assist->rowCenter(3));
        QVERIFY(!assist->listVisible());
        QVERIFY2(edit.toPlainText().startsWith(want), qPrintable(edit.toPlainText() + " is not " + want));
        QVERIFY(edit.hasFocus());

        // Typing goes on in the text after a click.
        QTest::keyClicks(&edit, "x");
        QVERIFY(edit.toPlainText().contains("x"));

        // The wheel over the text, with the list open, closes the list so that it doesn't float where the text was.
        edit.clear();
        QTest::keyClicks(&edit, "as");
        QVERIFY(assist->listVisible());
        QWheelEvent text(QPointF(300, 60), QPointF(), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(edit.viewport(), &text);
        QVERIFY(!assist->listVisible());

        // A click in the text closes it as well.
        QTest::keyClicks(&edit, "s");
        QVERIFY(assist->listVisible());
        QTest::mouseClick(edit.viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(10, 10));
        QVERIFY(!assist->listVisible());
    }

    void changingTheThemeWithTheEditorOpenRestylesTheListAndTheHint()
    {
        ThemeManager::instance().setMode(Theme::Mode::Dark, false);
        ScriptEdit edit;
        edit.resize(500, 200);
        edit.show();
        QTest::keyClicks(&edit, "template(");
        QTest::keyClick(&edit, Qt::Key_Home);
        QTest::keyClicks(&edit, "as");
        ScriptAssist *assist = edit.assist();
        QVERIFY(assist->listVisible());
        const QString dark = assist->listStyle();
        ThemeManager::instance().setMode(Theme::Mode::Light, false);
        QVERIFY(assist->listVisible());
        QVERIFY2(assist->listStyle() != dark, "the list kept the dark colors");
        QVERIFY(assist->listStyle().contains(ThemeManager::instance().colors().window.name()));
        // The text changed too, and the list still works.
        QCOMPARE(edit.palette().color(QPalette::Base), ThemeManager::instance().colors().editor);
        QTest::keyClick(&edit, Qt::Key_Escape);
        QVERIFY(!assist->listVisible());
        ThemeManager::instance().setMode(Theme::Mode::Dark, false);
    }

    // ---- a badge on an element whose picture isn't ready

    void aBadgeMarksAnImageThatIsBakingOrFailed()
    {
        QStandardPaths::setTestModeEnabled(true);
        QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/bake").removeRecursively();
        const QString realBaker = Exporter::bakerPath();
        QVERIFY(QFileInfo::exists(realBaker));
#ifdef Q_OS_WIN
        const QString slow = m_dir->filePath("slow_bake.cmd");
        QFile w(slow);
        QVERIFY(w.open(QIODevice::WriteOnly));
        w.write(QString("@echo off\r\nping -n 3 127.0.0.1 >nul\r\n\"%1\" %*\r\n").arg(QDir::toNativeSeparators(realBaker)).toLocal8Bit());
#else
        const QString slow = m_dir->filePath("slow_bake.sh");
        QFile w(slow);
        QVERIFY(w.open(QIODevice::WriteOnly));
        w.write(QString("#!/bin/sh\nsleep 2\nexec \"%1\" \"$@\"\n").arg(realBaker).toLocal8Bit());
        w.setPermissions(QFile::permissions(slow) | QFile::ExeUser);
#endif
        w.close();
        qputenv("MUI_BAKE", slow.toLocal8Bit());

        QImage pic(40, 20, QImage::Format_ARGB32);
        pic.fill(QColor(30, 120, 200));
        QVERIFY(pic.save(m_dir->filePath("good.png")));
        Project &p = m_win->m_project;
        p.memories = { { "flash", MemoryRegion::Kind::Mapped, 0x08040000u, 1024 * 1024, 16 } };
        Resource good, gone;
        good.name = "good"; good.source = "good.png"; good.memory = "flash";
        gone.name = "gone"; gone.source = "missing.png"; gone.memory = "flash";
        p.resources = { good, gone };
        Renderer::instance().forgetAssets();

        XmlResult parsed = XmlIO::parse("<mui><image id='a' x='5' y='5' src='good'/><image id='b' x='80' y='5' src='gone'/>"
                                        "<image id='c' x='160' y='5' src='nope'/><label id='d' x='5' y='100' text='x'/></mui>");
        QVERIFY(parsed.ok());
        m_win->m_doc->reset(parsed.root.release(), m_win->m_doc->device());
        DesignCanvas *canvas = m_win->m_canvas;
        canvas->renderNow();
        canvas->grab();

        // Right away: the good one is baking, and the one that names no resource is told so. The label has no badge.
        QCOMPARE(canvas->m_badges.size(), 3);
        auto badgeFor = [&](const QString &id) -> const DesignCanvas::Badge * {
            Node *n = nullptr;
            std::function<void(Node *)> find = [&](Node *x) {
                if (x->attr("id") == id) n = x;
                for (Node *c : x->children) if (c->isElement()) find(c);
            };
            find(m_win->m_doc->root());
            if (!n) return nullptr;
            const QRect r = canvas->toWidget(canvas->rectOf(n));
            for (const auto &b : canvas->m_badges)
                if (b.rect.center().x() > r.left() && b.rect.center().x() < r.right() + 1 && b.rect.center().y() >= r.top() && b.rect.center().y() < r.bottom()) return &b;
            return nullptr;
        };
        const auto *a = badgeFor("a");
        QVERIFY(a && a->mark == "…" && !a->failed);
        QVERIFY2(a->tip.contains("baking"), qPrintable(a->tip));
        const auto *c = badgeFor("c");
        QVERIFY(c && c->failed);
        QVERIFY2(c->tip.contains("no resource called “nope”"), qPrintable(c->tip));
        QVERIFY(!badgeFor("d"));

        // The tooltip shows when the pointer is over the mark.
        QHelpEvent help(QEvent::ToolTip, c->rect.center(), canvas->mapToGlobal(c->rect.center()));
        QVERIFY(QApplication::sendEvent(canvas, &help));
        QVERIFY(help.isAccepted());

        // When the baker finishes, the good one loses its mark and the missing file is marked with the reason.
        QSignalSpy changed(&Renderer::instance(), &Renderer::assetsChanged);
        QTRY_VERIFY_WITH_TIMEOUT(changed.count() >= 1, 20000);
        QVERIFY(Renderer::instance().waitForAssets(20000));
        canvas->renderNow();
        canvas->grab();
        QVERIFY2(!badgeFor("a"), "the good picture still has a badge");
        const auto *b = badgeFor("b");
        QVERIFY2(b && b->failed && b->mark == "!", "the missing file has no failed badge");
        QVERIFY2(b->tip.contains("gone"), qPrintable(b->tip));
        QVERIFY(badgeFor("c"));
        qunsetenv("MUI_BAKE");
        Renderer::instance().forgetAssets();
    }

    // ---- the memory map in the project properties

    void theBundleSettingsComeFromTheProjectProperties()
    {
        Project &p = m_win->m_project;
        p.memories = { { "flash", MemoryRegion::Kind::Mapped, 0x08040000u, 1024 * 1024, 16 },
                       { "qspi", MemoryRegion::Kind::External, 0, 1024 * 1024, 4096 } };
        p.resources.clear();
        p.bundle = BundleSettings();
        ProjectPropertiesDialog dialog(&p, 2);
        auto *split = dialog.findChild<QComboBox *>("bundleSplit");
        auto *fonts = dialog.findChild<QComboBox *>("sectionMemory2");
        QVERIFY(split && fonts && !fonts->isEnabled());
        split->setCurrentIndex(1);
        QVERIFY(fonts->isEnabled());
        fonts->setCurrentIndex(fonts->findData("qspi"));
        auto *memory = dialog.findChild<QComboBox *>("bundleMemory");
        memory->setCurrentIndex(memory->findData("flash"));
        dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        QVERIFY(p.bundle.split);
        QCOMPARE(p.bundle.memory, QString("flash"));
        QCOMPARE(p.bundle.sectionMemory[2], QString("qspi"));
    }

    void memoryMapFollowsTheDialogsFields()
    {
        Project &p = m_win->m_project;
        p.memories = { { "flash", MemoryRegion::Kind::Mapped, 0x08040000u, 1024 * 1024, 16 } };
        QFile data(m_dir->filePath("table.bin"));
        QVERIFY(data.open(QIODevice::WriteOnly));
        data.write("0123456789");
        data.close();
        Resource res;
        res.name = "table";
        res.kind = Resource::Kind::Data;
        res.source = m_dir->filePath("table.bin");
        res.memory = "flash";
        p.resources = { res };
        ProjectPropertiesDialog dialog(&p, 2);
        auto *tree = dialog.findChild<QTreeWidget *>("memoryMap");
        auto *table = dialog.findChild<QTableWidget *>("memoryTable");
        QVERIFY(tree && table);
        // The map lists what the memory holds, with sizes, without a build.
        QCOMPARE(tree->topLevelItemCount(), 1);
        QCOMPARE(tree->topLevelItem(0)->childCount(), 1);
        QVERIFY(tree->topLevelItem(0)->child(0)->text(2).endsWith(" B"));
        QVERIFY(tree->topLevelItem(0)->child(0)->text(1).startsWith("0x0804"));

        // A memory that is too small says by how much.
        table->item(0, 3)->setText("10");
        QVERIFY2(tree->topLevelItem(0)->text(0).contains("too many"), qPrintable(tree->topLevelItem(0)->text(0)));
        table->item(0, 3)->setText("1M");
        QVERIFY(!tree->topLevelItem(0)->text(0).contains("too many"));

        // A number that is still being typed doesn't break it.
        table->item(0, 3)->setText("1x");
        QCOMPARE(tree->topLevelItemCount(), 0);
        table->item(0, 3)->setText("1M");
        QCOMPARE(tree->topLevelItemCount(), 1);
        p.memories.clear();
    }

    // ---- designing inside a row, a column or a grid

    QStringList ids(Node *parent)
    {
        QStringList out;
        for (Node *c : parent->children) if (c->isElement()) out << c->attr("id");
        return out;
    }

    Node *byId(const QString &id)
    {
        Node *found = nullptr;
        std::function<void(Node *)> walk = [&](Node *n) { if (n->attr("id") == id) found = n; for (Node *c : n->children) if (c->isElement()) walk(c); };
        walk(m_win->m_doc->root());
        return found;
    }

    void loadLayoutScreen()
    {
        XmlResult parsed = XmlIO::parse("<mui>"
            "<row id='row' x='10' y='10' w='300' h='40' gap='10'>"
            "<button id='a' w='60' h='30'>A</button><button id='b' w='60' h='30'>B</button><button id='c' w='60' h='30'>C</button></row>"
            "<panel id='free' x='10' y='100' w='200' h='100'><button id='f' x='20' y='20' w='60' h='30'>F</button></panel></mui>");
        QVERIFY(parsed.ok());
        m_win->m_doc->reset(parsed.root.release(), m_win->m_doc->device());
        m_win->m_canvas->renderNow();
    }

    void aChildOfARowMovesInTheOrderAndNotByPosition()
    {
        loadLayoutScreen();
        DesignCanvas *cv = m_win->m_canvas;
        Node *row = byId("row");
        QCOMPARE(ids(row), QStringList({ "a", "b", "c" }));
        const QRect a = cv->rectOf(byId("a")), b = cv->rectOf(byId("b")), c = cv->rectOf(byId("c"));
        QVERIFY(a.right() < b.left() && b.right() < c.left());

        // Drag A past the middle of C: it goes last. Nothing writes x or y.
        QTest::mousePress(cv, Qt::LeftButton, Qt::NoModifier, cv->toWidget(a).center());
        QTest::mouseMove(cv, cv->toWidget(c).center() + QPoint(30, 0));
        QVERIFY(!cv->m_marker.isNull());                          // a line shows where it will land
        QVERIFY(cv->m_marker.left() > c.right());
        QTest::mouseRelease(cv, Qt::LeftButton, Qt::NoModifier, cv->toWidget(c).center() + QPoint(30, 0));
        QCOMPARE(ids(row), QStringList({ "b", "c", "a" }));
        QVERIFY(!byId("a")->has("x") && !byId("a")->has("y"));
        cv->renderNow();
        QVERIFY(cv->rectOf(byId("a")).left() > cv->rectOf(byId("c")).right());       // the runtime laid it out again

        // One undo puts it back.
        m_win->m_doc->undo()->undo();
        QCOMPARE(ids(row), QStringList({ "a", "b", "c" }));

        // Dropping it where it already is changes nothing, and Esc cancels a drag.
        cv->renderNow();
        const QRect b2 = cv->rectOf(byId("b"));
        const int steps = m_win->m_doc->undo()->index();
        QTest::mousePress(cv, Qt::LeftButton, Qt::NoModifier, cv->toWidget(b2).center());
        QTest::mouseMove(cv, cv->toWidget(b2).center() + QPoint(5, 0));
        QTest::mouseRelease(cv, Qt::LeftButton, Qt::NoModifier, cv->toWidget(b2).center() + QPoint(5, 0));
        QCOMPARE(m_win->m_doc->undo()->index(), steps);
        QTest::mousePress(cv, Qt::LeftButton, Qt::NoModifier, cv->toWidget(b2).center());
        QTest::mouseMove(cv, cv->toWidget(cv->rectOf(byId("c"))).center() + QPoint(30, 0));
        QTest::keyClick(cv, Qt::Key_Escape);
        QTest::mouseRelease(cv, Qt::LeftButton, Qt::NoModifier, cv->toWidget(b2).center());
        QCOMPARE(ids(row), QStringList({ "a", "b", "c" }));

        // The arrow keys don't write x or y, because the layout places it: Right moves it one place along the row. A child of a
        // panel still moves by pixels.
        m_win->m_session.select(byId("a"));
        QTest::keyClick(cv, Qt::Key_Right);
        QVERIFY(!byId("a")->has("x") && !byId("a")->has("y"));
        QCOMPARE(ids(row), QStringList({ "b", "a", "c" }));
        m_win->m_doc->undo()->undo();
        QCOMPARE(ids(row), QStringList({ "a", "b", "c" }));
        m_win->m_session.select(byId("f"));
        QTest::keyClick(cv, Qt::Key_Right);
        QCOMPARE(byId("f")->attr("x"), QString("21"));
    }

    void loadThreeFreeElements()
    {
        XmlResult parsed = XmlIO::parse("<mui>"
            "<button id='a' x='10' y='10' w='60' h='30'>A</button>"
            "<button id='b' x='100' y='10' w='60' h='30'>B</button>"
            "<label id='c' x='10' y='100' w='80' h='20'>C</label>"
            "<row id='row' x='150' y='100' w='150' h='40'><button id='r1' w='40' h='30'>1</button><button id='r2' w='40' h='30'>2</button></row></mui>");
        QVERIFY(parsed.ok());
        m_win->m_doc->reset(parsed.root.release(), m_win->m_doc->device());
        m_win->m_session.select(nullptr);
        m_win->m_canvas->renderNow();
    }

    void shiftAddsToTheSelectionAndAPlainClickCollapsesIt()
    {
        loadThreeFreeElements();
        DesignCanvas *cv = m_win->m_canvas;
        auto at = [&](const char *id) { return cv->toWidget(cv->rectOf(byId(id))).center(); };
        QTest::mouseClick(cv, Qt::LeftButton, Qt::NoModifier, at("a"));
        QTest::mouseClick(cv, Qt::LeftButton, Qt::ShiftModifier, at("b"));
        QTest::mouseClick(cv, Qt::LeftButton, Qt::ControlModifier, at("c"));
        QCOMPARE(m_win->m_session.selection(), QList<Node *>({ byId("a"), byId("b"), byId("c") }));
        QCOMPARE(m_win->m_session.selected(), byId("a"));
        QTest::mouseClick(cv, Qt::LeftButton, Qt::ShiftModifier, at("b"));              // takes it out
        QCOMPARE(m_win->m_session.selection(), QList<Node *>({ byId("a"), byId("c") }));
        QTest::mouseClick(cv, Qt::LeftButton, Qt::NoModifier, at("c"));                 // no move: only this one stays
        QCOMPARE(m_win->m_session.selection(), QList<Node *>({ byId("c") }));
    }

    void aRubberBandSelectsTheElementsItTouches()
    {
        loadThreeFreeElements();
        DesignCanvas *cv = m_win->m_canvas;
        const QRect a = cv->toWidget(cv->rectOf(byId("a"))), b = cv->toWidget(cv->rectOf(byId("b")));
        const QPoint from = a.topLeft() - QPoint(6, 6);                                  // an empty place
        const QPoint to = b.bottomRight() + QPoint(6, 6);
        QTest::mousePress(cv, Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(cv, from + QPoint(20, 20));
        QTest::mouseMove(cv, to);
        QVERIFY(cv->m_bandMoved);
        QTest::mouseRelease(cv, Qt::LeftButton, Qt::NoModifier, to);
        const QList<Node *> got = m_win->m_session.selection();
        QCOMPARE(QSet<Node *>(got.begin(), got.end()), QSet<Node *>({ byId("a"), byId("b") }));
        // A click on an empty place without a move selects the screen, and ends the band.
        QTest::mouseClick(cv, Qt::LeftButton, Qt::NoModifier, from);
        QCOMPARE(m_win->m_session.selected(), m_win->m_doc->root());
        QVERIFY(!cv->m_band);
    }

    void severalMoveTogetherAsOneUndoStep()
    {
        loadThreeFreeElements();
        DesignCanvas *cv = m_win->m_canvas;
        m_win->m_session.setSelection({ byId("a"), byId("b"), byId("r1") });
        const int steps = m_win->m_doc->undo()->index();
        const QPoint from = cv->toWidget(cv->rectOf(byId("a"))).center();
        QTest::mousePress(cv, Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(cv, from + QPoint(10, 10));
        QTest::mouseMove(cv, from + QPoint(40, 20));
        const int dx = int(std::lround(40.0 / cv->m_zoom)), dy = int(std::lround(20.0 / cv->m_zoom));
        QCOMPARE(byId("b")->attr("x"), QString::number(100 + dx));                      // it follows while dragging
        QTest::mouseRelease(cv, Qt::LeftButton, Qt::NoModifier, from + QPoint(40, 20));
        QCOMPARE(byId("a")->attr("x"), QString::number(10 + dx));
        QCOMPARE(byId("a")->attr("y"), QString::number(10 + dy));
        QCOMPARE(byId("b")->attr("y"), QString::number(10 + dy));
        QVERIFY(!byId("r1")->has("x"));                                                 // the row places it
        QCOMPARE(m_win->m_session.selection().size(), 3);                              // the set stays
        QCOMPARE(m_win->m_doc->undo()->index() - steps, 1);                             // one macro holds both moves
        m_win->m_doc->undo()->undo();
        QCOMPARE(m_win->m_doc->undo()->index(), steps);
        QCOMPARE(byId("a")->attr("x"), QString("10"));
        QCOMPARE(byId("b")->attr("x"), QString("100"));
    }

    void arrowsMoveEverySelectedElementAndDeleteRemovesThem()
    {
        loadThreeFreeElements();
        DesignCanvas *cv = m_win->m_canvas;
        m_win->m_session.setSelection({ byId("a"), byId("c") });
        QTest::keyClick(cv, Qt::Key_Right, Qt::ShiftModifier);
        QCOMPARE(byId("a")->attr("x"), QString("20"));
        QCOMPARE(byId("c")->attr("x"), QString("20"));
        QCOMPARE(byId("b")->attr("x"), QString("100"));
        m_win->m_doc->undo()->undo();                                                   // one step for both
        QCOMPARE(byId("a")->attr("x"), QString("10"));
        QCOMPARE(byId("c")->attr("x"), QString("10"));
        m_win->deleteSelected();
        QVERIFY(!byId("a") && !byId("c") && byId("b"));
        m_win->m_doc->undo()->undo();
        QVERIFY(byId("a") && byId("c"));
    }

    // The enabled state of the Arrange commands, for 0, 1, 2, and 3 selected and a child of a row.
    bool alignOn() { return m_win->m_alignActions[0]->isEnabled(); }
    bool distributeOn() { return m_win->m_distributeActions[0]->isEnabled(); }
    bool sameSizeOn() { return m_win->m_sizeActions[0]->isEnabled(); }

    void theArrangeCommandsAreEnabledForWhatIsSelected()
    {
        loadThreeFreeElements();
        auto &s = m_win->m_session;
        s.select(nullptr);
        QVERIFY(!alignOn() && !distributeOn() && !sameSizeOn());
        s.select(m_win->m_doc->root());
        QVERIFY(!alignOn() && !sameSizeOn());                       // the screen itself doesn't arrange
        s.select(byId("a"));
        QVERIFY(alignOn() && !distributeOn() && !sameSizeOn());
        s.setSelection({ byId("a"), byId("b") });
        QVERIFY(alignOn() && !distributeOn() && sameSizeOn());
        s.setSelection({ byId("a"), byId("b"), byId("c") });
        QVERIFY(alignOn() && distributeOn() && sameSizeOn());
        // A child of a row: the row takes the setting, so align is on. Along the row it can spread (horizontally), and across it can't.
        s.select(byId("r1"));
        QVERIFY(alignOn() && distributeOn() && !m_win->m_distributeActions[1]->isEnabled() && !sameSizeOn());
        s.setSelection({ byId("r1"), byId("r2") });
        QVERIFY(alignOn() && distributeOn() && sameSizeOn());
        s.setSelection({ byId("a"), byId("r1") });                    // a free one and a placed one: only the free one arranges
        QVERIFY(alignOn() && !distributeOn());
    }

    void everyArrangeCommandHasAShortcutAMenuEntryAndAToolbarButton()
    {
        QSet<QKeySequence> keys;
        QList<QAction *> all = m_win->m_alignActions + m_win->m_distributeActions + m_win->m_sizeActions;
        QCOMPARE(all.size(), 11);
        QMenu *arrange = nullptr;
        for (QAction *a : m_win->menus()->actions())
            if (a->text() == "&Arrange") arrange = a->menu();
        QVERIFY(arrange);
        for (QAction *a : all) {
            QVERIFY2(!a->shortcut().isEmpty(), qPrintable(a->text()));
            QVERIFY2(!a->icon().isNull(), qPrintable(a->text() + " has no icon"));
            QVERIFY2(!keys.contains(a->shortcut()), qPrintable(a->text()));        // no two share one
            keys.insert(a->shortcut());
            QVERIFY2(m_win->m_arrangeBar->actions().contains(a), qPrintable(a->text()));
            QVERIFY(!a->toolTip().isEmpty() && a->toolTip().contains(a->shortcut().toString(QKeySequence::NativeText)));
            bool inMenu = false;
            for (QAction *top : arrange->actions())
                if (top->menu() && top->menu()->actions().contains(a)) inMenu = true;
            QVERIFY2(inMenu, qPrintable(a->text()));
        }
        // None takes a shortcut that another command already has.
        for (QAction *other : m_win->findChildren<QAction *>())
            if (!all.contains(other) && !other->shortcut().isEmpty()) QVERIFY2(!keys.contains(other->shortcut()), qPrintable(other->text()));
    }

    // Cut, copy, duplicate, and paste work on the whole selection. A set goes to the clipboard in an `mui` element, which is a
    // document that the runtime reads. Each paste goes 8 pixels further than the one before, until the next copy.
    void theClipboardCommandsTakeTheWholeSelection()
    {
        loadThreeFreeElements();
        auto &s = m_win->m_session;
        const int all = int(m_win->m_doc->root()->children.size());
        s.setSelection({ byId("b"), byId("a") });                   // selected in the other order: the document's order counts
        m_win->copy(true);                                          // cut
        QCOMPARE(int(m_win->m_doc->root()->children.size()), all - 2);
        const QString text = QApplication::clipboard()->text();
        XmlResult parsed = XmlIO::parse(text);
        QVERIFY(parsed.ok());
        QCOMPARE(parsed.root->tag, QString("mui"));
        QCOMPARE(int(parsed.root->children.size()), 2);
        QCOMPARE(parsed.root->children[0]->attr("id"), QString("a"));
        // The text is a screen that the runtime reads, with both elements on it.
        loadForProperties(text.toUtf8());
        m_win->m_canvas->renderNow();
        QVERIFY(m_win->m_canvas->problems().isEmpty());
        QVERIFY(byId("a") && byId("b"));
        loadThreeFreeElements();
        s.setSelection({ byId("b"), byId("a") });
        m_win->copy(true);
        const int steps = m_win->m_doc->undo()->index();
        m_win->paste();
        QCOMPARE(int(m_win->m_doc->root()->children.size()), all);
        QCOMPARE(m_win->m_doc->undo()->index() - steps, 1);          // one undo step
        QCOMPARE(s.selection().size(), 2);
        QCOMPARE(byId("a")->attr("x"), QString("18"));              // 8 further than the original 10
        QCOMPARE(byId("b")->attr("x"), QString("108"));
        m_win->paste();                                              // a second paste: 16 further, and new names
        QCOMPARE(int(m_win->m_doc->root()->children.size()), all + 2);
        QCOMPARE(s.selected()->attr("x").toInt() % 8, 2);
        QStringList xs;
        for (Node *n : s.selection()) xs << n->attr("x");
        QCOMPARE(xs, QStringList({ "26", "116" }));
        QVERIFY(s.selected()->attr("id") != "a");
        // A new copy starts the count again.
        s.select(byId("c"));
        m_win->copy(false);
        m_win->paste();
        QCOMPARE(s.selected()->attr("x"), QString("18"));
        // Duplicate takes the set too, and a child that is inside another selected element isn't copied twice.
        s.setSelection({ byId("c"), byId("row"), byId("r1") });
        const int before = int(m_win->m_doc->root()->children.size());
        m_win->duplicateSelected();
        QCOMPARE(int(m_win->m_doc->root()->children.size()), before + 2);
        QCOMPARE(s.selection().size(), 2);
        QCOMPARE(int(byId("row")->children.size()), 2);             // the row's own children stay as they were
        m_win->m_doc->undo()->undo();
        QCOMPARE(int(m_win->m_doc->root()->children.size()), before);
    }

    // Select All takes the siblings of the primary, Select All on the Screen takes every element, and the primary stays first.
    void selectAllTakesTheSiblingsOrTheScreen()
    {
        loadThreeFreeElements();
        auto &s = m_win->m_session;
        s.select(byId("b"));
        m_win->aSelectAll->trigger();
        QCOMPARE(s.selection().size(), 4);                         // a, b, c, and the row
        QCOMPARE(s.selected(), byId("b"));
        QVERIFY(!s.isSelected(byId("r1")));
        m_win->aSelectScreen->trigger();
        QCOMPARE(s.selection().size(), 6);                         // and the two buttons in the row
        QCOMPARE(s.selected(), byId("b"));
        QVERIFY(!s.isSelected(m_win->m_doc->root()));
        s.select(byId("r1"));
        m_win->aSelectAll->trigger();
        QCOMPARE(s.selection().size(), 2);                         // the siblings inside the row
        QVERIFY(m_win->aSelectAll->shortcut() == QKeySequence(QKeySequence::SelectAll));
        QVERIFY(m_win->aSelectScreen->shortcut() == QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_A));
    }

    // With several elements selected the panel says how many, shows the rows that all of them have, marks the rows whose values
    // differ, and an edit sets all of them as one undo step.
    void aSetOfElementsIsEditedTogether()
    {
        loadForProperties("<mui><button id='a' x='10' radius='4' bg='#112233'>A</button><button id='b' x='20' radius='4'>B</button>"
                          "<label id='l' x='30'>L</label></mui>");
        auto &s = m_win->m_session;
        s.setSelection({ byId("a"), byId("b") });
        QTreeWidget *tree = m_win->findChild<QTreeWidget *>("propertyTree");
        auto labels = [&] {
            QStringList l;
            std::function<void(QTreeWidgetItem *)> walk = [&](QTreeWidgetItem *it) { l << it->text(0); for (int k = 0; k < it->childCount(); ++k) walk(it->child(k)); };
            for (int k = 0; k < tree->topLevelItemCount(); ++k) walk(tree->topLevelItem(k));
            return l;
        };
        QStringList l = labels();
        QVERIFY(m_win->findChild<QLabel *>("propHelp")->text().contains("2 selected"));
        QVERIFY(m_win->m_selectionLabel->text().contains("2 selected"));
        QVERIFY(l.contains("Left  (mixed)"));                        // 10 and 20
        QVERIFY(l.contains("Corner radius") && !l.contains("Corner radius  (mixed)"));   // both 4
        QVERIFY(!l.contains("Name") && !l.contains("Text"));          // one element's own
        auto *radius = qobject_cast<QSpinBox *>(propertyEditor("Corner radius"));
        QVERIFY(radius);
        const int steps = m_win->m_doc->undo()->index();
        radius->setValue(9);
        QCOMPARE(byId("a")->attr("radius"), QString("9"));
        QCOMPARE(byId("b")->attr("radius"), QString("9"));
        QCOMPARE(byId("l")->attr("radius"), QString());              // not selected
        QCOMPARE(m_win->m_doc->undo()->index() - steps, 1);
        m_win->m_doc->undo()->undo();
        QCOMPARE(byId("b")->attr("radius"), QString("4"));
        // A different kind of element: only the rows that both have.
        s.setSelection({ byId("l"), byId("a") });             // the label first: its Wrapping is not one that the button has
        l = labels();
        QVERIFY(l.contains("Left  (mixed)") || l.contains("Left"));
        QVERIFY(!l.contains("Wrapping"));
        QVERIFY(l.contains("On click") || l.contains("On click  (mixed)"));   // every element gets a click
        QVERIFY(l.contains("Opacity"));
    }

    // Group puts free elements in a panel with no box, at their bounding box, and every child stays where it is on the screen. One
    // undo step, and the panel is named group1, group2, and so on.
    void groupKeepsEveryElementWhereItIs()
    {
        loadThreeFreeElements();
        auto &s = m_win->m_session;
        auto abs = [&](const char *id) { m_win->m_canvas->renderNow(); return m_win->m_canvas->rectOf(byId(id)); };
        const QRect a = abs("a"), b = abs("b"), c = abs("c");
        s.setSelection({ byId("a"), byId("b") });
        QString why;
        QVERIFY(m_win->canGroup(&why));
        const int steps = m_win->m_doc->undo()->index();
        m_win->aGroup->trigger();
        QCOMPARE(m_win->m_doc->undo()->index() - steps, 1);
        Node *g = byId("group1");
        QVERIFY(g);
        QCOMPARE(g->tag, QString("panel"));
        QCOMPARE(g->attr("bg"), QString("none"));
        QVERIFY(g->isGroup());
        QCOMPARE(byId("a")->parent, g);
        QCOMPARE(byId("b")->parent, g);
        QCOMPARE(byId("c")->parent, m_win->m_doc->root());
        QCOMPARE(g->attr("x"), QString("10"));                       // the box around a and b
        QCOMPARE(g->attr("w"), QString("150"));
        QCOMPARE(byId("a")->attr("x"), QString("0"));                // from the corner of the group
        QCOMPARE(byId("b")->attr("x"), QString("90"));
        QCOMPARE(abs("a"), a);
        QCOMPARE(abs("b"), b);
        QCOMPARE(abs("c"), c);
        QCOMPARE(s.selected(), g);
        // The group takes the place of the topmost element that it took, so c is still above it.
        QCOMPARE(m_win->m_doc->root()->children.indexOf(g), 0);
        QCOMPARE(m_win->m_doc->root()->children.indexOf(byId("c")), 1);
        m_win->m_doc->undo()->undo();
        QVERIFY(!byId("group1"));
        QCOMPARE(abs("a"), a);
        QCOMPARE(byId("a")->attr("x"), QString("10"));
        m_win->m_doc->undo()->redo();
        // A second group has the next number.
        s.setSelection({ byId("c"), byId("group1") });
        m_win->aGroup->trigger();
        QVERIFY(byId("group2"));
        QCOMPARE(byId("group1")->parent, byId("group2"));
        QCOMPARE(abs("a"), a);
        QCOMPARE(abs("c"), c);
    }

    // The children of a row, column, or grid are placed by it, so they can't be grouped, and the tooltip says why. Mixed with
    // free elements, the whole selection is refused.
    void aLayoutChildCannotBeGrouped()
    {
        loadThreeFreeElements();
        auto &s = m_win->m_session;
        s.select(byId("r1"));
        QString why;
        QVERIFY(!m_win->canGroup(&why));
        QVERIFY(why.contains("row, column, or grid"));
        QVERIFY(!m_win->aGroup->isEnabled());
        QVERIFY(m_win->aGroup->toolTip().contains("row, column, or grid"));
        s.setSelection({ byId("a"), byId("r1") });
        QVERIFY(!m_win->canGroup(&why));
        const int steps = m_win->m_doc->undo()->index();
        m_win->aGroup->trigger();                                   // dimmed, so nothing happens
        m_win->groupSelection();                                     // and calling it says so, and changes nothing
        QCOMPARE(m_win->m_doc->undo()->index(), steps);
        // Elements of different containers.
        s.setSelection({ byId("a"), byId("r1") });
        loadForProperties("<mui><panel id='p' x='0' y='0' w='100' h='100'><button id='in' x='5' y='5'>I</button></panel><button id='out' x='120' y='5'>O</button></mui>");
        s.setSelection({ byId("in"), byId("out") });
        QVERIFY(!m_win->canGroup(&why));
        QVERIFY(why.contains("same container"));
    }

    // A percent stays a percent, of the group now. A position of 50% of a 200 px screen is 100 px, and in a group 120 px wide at 40 it
    // is 50 of 120: 41%, which is 49, so the child can move by a pixel, and the status bar says so. Where it fits exactly, nothing moves.
    void aPercentChildStaysAPercentInAGroup()
    {
        loadForProperties("<mui><panel id='p' x='0' y='0' w='200' h='100'>"
                          "<button id='a' x='50%' y='10' w='40' h='20'>A</button><button id='b' x='150' y='10' w='40' h='20'>B</button></panel></mui>");
        auto &s = m_win->m_session;
        m_win->m_canvas->renderNow();
        const QRect a = m_win->m_canvas->rectOf(byId("a"));
        s.setSelection({ byId("a"), byId("b") });
        m_win->aGroup->trigger();
        QVERIFY(byId("a")->attr("x").endsWith('%'));                 // never turned into pixels
        QVERIFY(byId("a")->attr("y") == "0");
        m_win->m_canvas->renderNow();
        QCOMPARE(m_win->m_canvas->rectOf(byId("a")).y(), a.y());
        QVERIFY(std::abs(m_win->m_canvas->rectOf(byId("a")).x() - a.x()) <= 1);
        // The same through Ungroup: back in the panel, a percent of the panel.
        m_win->aUngroup->trigger();
        QVERIFY(!byId("group1"));
        QVERIFY(byId("a")->attr("x").endsWith('%'));
        m_win->m_canvas->renderNow();
        QVERIFY(std::abs(m_win->m_canvas->rectOf(byId("a")).x() - a.x()) <= 1);
    }

    // Ungroup puts the children back where they are on the screen, in the order they had, and takes the panel away. A group that has
    // a class, a name that you chose, or a handler asks first.
    void ungroupPutsTheElementsBack()
    {
        loadThreeFreeElements();
        auto &s = m_win->m_session;
        auto abs = [&](const char *id) { m_win->m_canvas->renderNow(); return m_win->m_canvas->rectOf(byId(id)); };
        const QRect a = abs("a"), b = abs("b");
        s.setSelection({ byId("a"), byId("b") });
        m_win->aGroup->trigger();
        QVERIFY(m_win->aUngroup->isEnabled());
        s.select(byId("a"));                                          // not a group
        QVERIFY(!m_win->aUngroup->isEnabled());
        QVERIFY(m_win->aUngroup->toolTip().contains("Select a group"));
        s.select(byId("group1"));
        const int steps = m_win->m_doc->undo()->index();
        m_win->aUngroup->trigger();
        QCOMPARE(m_win->m_doc->undo()->index() - steps, 1);
        QCOMPARE(m_asked, 0);                                         // a name that Studio gave: no question
        QVERIFY(!byId("group1"));
        QCOMPARE(byId("a")->parent, m_win->m_doc->root());
        QCOMPARE(byId("a")->attr("x"), QString("10"));
        QCOMPARE(abs("a"), a);
        QCOMPARE(abs("b"), b);
        QCOMPARE(s.selection().size(), 2);
        m_win->m_doc->undo()->undo();
        QVERIFY(byId("group1"));
        // A group with a class asks. Keep: the panel stays and is empty. Remove: it goes.
        s.select(byId("group1"));
        m_win->m_doc->setAttr(byId("group1"), "class", "tools");
        answer({ QMessageBox::No });
        m_win->aUngroup->trigger();
        QCOMPARE(m_asked, 1);
        QVERIFY(byId("group1") && byId("group1")->children.isEmpty());
        QCOMPARE(abs("a"), a);
        m_win->m_doc->undo()->undo();
        s.select(byId("group1"));
        answer({ QMessageBox::Cancel });
        m_win->aUngroup->trigger();
        QVERIFY(byId("group1") && byId("a")->parent == byId("group1"));       // nothing changed
        answer({ QMessageBox::Yes });
        s.select(byId("group1"));
        m_win->aUngroup->trigger();
        QVERIFY(!byId("group1"));
        QCOMPARE(abs("b"), b);
    }

    // The group of the export: a panel with no box, as the code that the exporter writes calls it, behind MUI_CFG_PANEL_NONE, and config.h
    // turns the switch on only when a screen has a group.
    void theExportTurnsTheBoxOffBehindTheSwitch()
    {
        QTemporaryDir dir;
        Project p;
        p.create(dir.filePath("g.muiproj"), "g");
        QFile f(p.resolve("main.screen"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("<mui><panel id='group1' x='0' y='0' w='100' h='50' bg='none'><button id='b'>B</button></panel></mui>");
        f.close();
        p.screens << "main.screen";
        QString err;
        QVERIFY2(p.inlineScreenFiles(&err), qPrintable(err));
        QVERIFY2(p.save(&err), qPrintable(err));
        StaticExportOptions o;
        StaticExportReport r = StaticExporter::run(p, o);
        QVERIFY2(r.errors.isEmpty(), qPrintable(r.errors.join("; ")));
        QFile c(QDir(r.outputDir).filePath("ui.c"));
        QVERIFY(c.open(QIODevice::ReadOnly));
        const QString code = QString::fromUtf8(c.readAll());
        const int at = code.indexOf("mui_panel_set_box(");
        QVERIFY(at > 0);
        QVERIFY(code.lastIndexOf("#if MUI_CFG_PANEL_NONE", at) > code.lastIndexOf("#endif", at));     // inside its own switch
        QVERIFY(!code.contains("mui_panel_set_color"));                                               // "none" is not a color
        QFile h(QDir(r.outputDir).filePath("config.h"));
        QVERIFY(h.open(QIODevice::ReadOnly));
        QVERIFY(QString::fromUtf8(h.readAll()).contains("#define MUI_CFG_PANEL_NONE 1"));
    }

    // A row whose values differ is blank and says "(mixed)", so that the box can't be read as one value. Typing a value sets all.
    void aMixedRowIsBlankAndTypingSetsAll()
    {
        loadForProperties("<mui><button id='a' x='10' bg='#112233' checked='true'>A</button><button id='b' x='20'>B</button></mui>");
        auto &s = m_win->m_session;
        s.setSelection({ byId("a"), byId("b") });
        auto *left = qobject_cast<QLineEdit *>(propertyEditor("Left  (mixed)"));
        QVERIFY(left);
        QVERIFY(left->text().isEmpty());
        QCOMPARE(left->placeholderText(), QString("(mixed)"));
        auto *top = qobject_cast<QSpinBox *>(propertyEditor("Corner radius"));
        QVERIFY(top);
        auto *bg = propertyEditor("Background  (mixed)");
        QVERIFY(bg);
        QLineEdit *bgText = bg->findChild<QLineEdit *>();
        QVERIFY(bgText && bgText->text().isEmpty() && bgText->placeholderText() == "(mixed)");
        // The same value in both: the box shows it again.
        left->setText("15");
        emit left->textEdited("15");
        QCOMPARE(byId("a")->attr("x"), QString("15"));
        QCOMPARE(byId("b")->attr("x"), QString("15"));
        left = qobject_cast<QLineEdit *>(propertyEditor("Left"));
        QVERIFY(left && left->text() == "15" && left->placeholderText() != "(mixed)");
        // A color typed into the blank box goes to both.
        bgText->setText("red");
        emit bgText->textEdited("red");
        QCOMPARE(byId("a")->attr("bg"), QString("red"));
        QCOMPARE(byId("b")->attr("bg"), QString("red"));
        QVERIFY(propertyEditor("Background"));
        // A check box that is on for one is neither on nor off.
        s.select(byId("a"));
        s.setSelection({ byId("a"), byId("b") });
        QWidget *chk = propertyEditor("Checked (toggle)  (mixed)");
        if (!chk) chk = propertyEditor("Checked  (mixed)");
        if (auto *box = qobject_cast<QCheckBox *>(chk)) QCOMPARE(box->checkState(), Qt::PartiallyChecked);
    }

    // Ctrl+A is Select All for the screen, and it must not take the key from a box that is being typed in. The widgets that edit text
    // accept the ShortcutOverride that Qt sends before it runs a shortcut, so the key goes to them.
    void selectAllKeyStaysWithATextBox()
    {
        auto claims = [](QWidget *w) {
            QKeyEvent e(QEvent::ShortcutOverride, Qt::Key_A, Qt::ControlModifier, "a");
            e.setAccepted(false);
            QCoreApplication::sendEvent(w, &e);
            return e.isAccepted();
        };
        ScriptEdit script;
        QLineEdit line;
        QPlainTextEdit plain;
        QVERIFY(claims(&script));
        QVERIFY(claims(&line));
        QVERIFY(claims(&plain));
        QVERIFY(claims(m_win->findChild<QLineEdit *>("propertySearch")));
        QSpinBox spin;
        QVERIFY(claims(spin.findChild<QLineEdit *>()));
        // The canvas does not claim it, so the shortcut runs there.
        QVERIFY(!claims(m_win->m_canvas));
        // The action has the standard key, and it is in the Edit menu.
        QCOMPARE(m_win->aSelectAll->shortcut(), QKeySequence(QKeySequence::SelectAll));
    }

    // The line "Also set in the file" removes what it lists, and Ctrl+Backspace in an editor resets its value. Each is one undo step.
    void hiddenValuesCanBeRemovedAndAValueCanBeResetByKey()
    {
        loadForProperties("<mui><label id='l' bg='#112233' radius='4' color='#ffffff'>L</label></mui>");
        auto &s = m_win->m_session;
        s.select(byId("l"));
        auto *grid = m_win->findChild<PropertyGrid *>();
        QVERIFY(grid);
        const int steps = m_win->m_doc->undo()->index();
        grid->removeAlsoInFile();
        QVERIFY(!byId("l")->has("bg") && !byId("l")->has("radius"));
        QVERIFY(byId("l")->has("color"));                                       // what the panel shows stays
        QCOMPARE(m_win->m_doc->undo()->index() - steps, 1);
        m_win->m_doc->undo()->undo();
        QVERIFY(byId("l")->has("bg") && byId("l")->has("radius"));
        // Ctrl+Backspace in the editor of a set value.
        // The shortcut belongs to the editor and is Ctrl+Backspace. A key press needs an active window, which the offscreen test
        // doesn't have, so the test fires the shortcut itself.
        auto *sc = propertyEditor("Text color")->findChild<QShortcut *>();
        QVERIFY(sc);
        QVERIFY(sc->key() == QKeySequence(Qt::CTRL | Qt::Key_Backspace));
        QVERIFY(sc->context() == Qt::WidgetWithChildrenShortcut);
        emit sc->activated();
        QVERIFY(!byId("l")->has("color"));
        m_win->m_doc->undo()->undo();
        QVERIFY(byId("l")->has("color"));
    }

    // An element that the file places in percent keeps its percent when you move or align it. When no whole percent gives the
    // distance, nothing changes and the status bar says so.
    void aPercentPositionStaysAPercent()
    {
        loadForProperties("<mui><panel id='p' x='0' y='0' w='200' h='100'><button id='b' x='50%' y='10' w='40' h='20'>B</button></panel></mui>");
        auto &s = m_win->m_session;
        m_win->m_canvas->renderNow();
        s.select(byId("b"));
        QCOMPARE(m_win->m_canvas->rectOf(byId("b")).x(), 100);
        // A step of 2 is 1%: it is exact, and it stays a percent.
        m_win->m_canvas->nudge(2, 0);
        QCOMPARE(byId("b")->attr("x"), QString("51%"));
        // A step of 1 is half a percent: nothing changes, and the status bar says why.
        m_win->statusBar()->clearMessage();
        m_win->m_canvas->nudge(1, 0);
        QCOMPARE(byId("b")->attr("x"), QString("51%"));
        QVERIFY(m_win->statusBar()->currentMessage().contains("percent"));
        QCOMPARE(byId("b")->attr("y"), QString("10"));                              // a number stays a number
        m_win->m_canvas->nudge(0, 3);
        QCOMPARE(byId("b")->attr("y"), QString("13"));
        // Align Right on a percent element: the right edge lines up with the parent's, as a percent when it is exact, and kept when not.
        m_win->m_canvas->renderNow();
        m_win->m_alignActions[2]->trigger();                                       // right: x would be 160 = 80%
        QCOMPARE(byId("b")->attr("x"), QString("80%"));
        QVERIFY(!byId("b")->attr("x").contains("160"));
        m_win->m_alignActions[1]->trigger();                                       // center: x = 80 = 40%
        QCOMPARE(byId("b")->attr("x"), QString("40%"));
        // Step and Repeat: the copies keep the percent too.
        m_win->stepAndRepeat(1, 20, 0);                                            // 20 pixels = 10%
        QCOMPARE(m_win->m_session.selected()->attr("x"), QString("50%"));
    }

    // A dimmed command says in its tooltip what it needs, the Step and Repeat box starts from the last values, and every Arrange
    // command is in the toolbar at the default window width (no extension button) and in the command palette's menus.
    void dimmedArrangeCommandsSayWhyAndTheLastValuesAreKept()
    {
        loadThreeFreeElements();
        auto &s = m_win->m_session;
        s.select(byId("a"));
        QVERIFY(!m_win->m_distributeActions[0]->isEnabled());
        QVERIFY(m_win->m_distributeActions[0]->toolTip().contains("three or more"));
        QVERIFY(!m_win->m_sizeActions[0]->isEnabled());
        QVERIFY(m_win->m_sizeActions[0]->toolTip().contains("two or more"));
        QVERIFY(!m_win->m_gapActions[0]->isEnabled() && m_win->m_gapActions[0]->toolTip().contains("two or more"));
        s.setSelection({ byId("a"), byId("b"), byId("c") });
        QVERIFY(m_win->m_distributeActions[0]->isEnabled());
        QVERIFY(!m_win->m_distributeActions[0]->toolTip().contains("Select three"));        // enabled: no reason
        QVERIFY(m_win->m_distributeActions[0]->toolTip().contains("Distribute"));           // and the text stays
        // A child of a row has no x and y, and the parent commands say so.
        s.select(byId("r1"));
        QVERIFY(!m_win->m_parentActions[0]->isEnabled());
        QVERIFY(m_win->m_parentActions[0]->toolTip().contains("row, column, or grid"));
        // The last step is kept.
        QSettings().setValue("arrange/stepDx", 33);
        QSettings().setValue("arrange/stepCount", 7);
        QDialog *d = m_win->stepDialog();
        QCOMPARE(d->findChild<QSpinBox *>("stepDx")->value(), 33);
        QCOMPARE(d->findChild<QSpinBox *>("stepCount")->value(), 7);
        delete d;
        QSettings().remove("arrange");
        // The toolbar has room for every command at the default size.
        m_win->resize(1280, 800);
        QApplication::processEvents();
        auto *bar = m_win->findChild<QToolBar *>("arrange");
        QVERIFY(bar);
        QToolButton *ext = bar->findChild<QToolButton *>("qt_toolbar_ext_button");
        QVERIFY(!ext || !ext->isVisible());
        for (QAction *a : m_win->m_parentActions) QVERIFY(bar->actions().contains(a));
        // Every Arrange command is in a menu, so the command palette lists it.
        QMenu *menu = m_win->findChild<QMenu *>("arrangeMenu");
        QVERIFY(menu);
        QStringList names;
        std::function<void(QMenu *)> walk = [&](QMenu *m) { for (QAction *a : m->actions()) { if (a->menu()) walk(a->menu()); else names << a->text().remove('&'); } };
        walk(menu);
        for (const char *want : { "Center in Parent", "Fill Parent", "Align Left", "Distribute Horizontally", "Same Size", "Step and Repeat…" })
            QVERIFY2(names.contains(want), want);
    }

    void theParentToolsWriteNumbersAsOneUndoStep()
    {
        loadForProperties("<mui><panel id='p' x='20' y='10' w='200' h='100'><button id='b' x='3' y='4' w='40' h='20'>B</button>"
                          "<button id='c' x='50' y='60' w='30' h='20'>C</button></panel></mui>");
        auto &s = m_win->m_session;
        m_win->m_canvas->renderNow();
        s.setSelection({ byId("b"), byId("c") });
        QVERIFY(m_win->m_parentActions[0]->isEnabled());
        const int steps = m_win->m_doc->undo()->index();
        m_win->m_parentActions[0]->trigger();                  // center in parent
        QCOMPARE(byId("b")->attr("x"), QString("80"));
        QCOMPARE(byId("b")->attr("y"), QString("40"));
        QCOMPARE(byId("c")->attr("x"), QString("85"));
        QCOMPARE(m_win->m_doc->undo()->index() - steps, 1);
        m_win->m_doc->undo()->undo();
        QCOMPARE(byId("b")->attr("x"), QString("3"));
        m_win->m_parentActions[1]->trigger();                  // fill width
        QCOMPARE(byId("b")->attr("x"), QString("0"));
        QCOMPARE(byId("b")->attr("w"), QString("200"));
        QCOMPARE(byId("b")->attr("h"), QString("20"));         // the height stays
        m_win->m_parentActions[3]->trigger();                  // fill parent
        QCOMPARE(byId("c")->attr("h"), QString("100"));
        QCOMPARE(byId("c")->attr("y"), QString("0"));
        // The commands wait for a free element.
        s.select(m_win->m_doc->root());
        QVERIFY(!m_win->m_parentActions[0]->isEnabled());
        s.select(byId("b"));
        QVERIFY(m_win->m_parentActions[0]->isEnabled());
    }

    void aGapBetweenElementsIsSetInTheOrderTheyHave()
    {
        loadThreeFreeElements();
        auto &s = m_win->m_session;
        s.select(byId("a"));
        QVERIFY(!m_win->m_gapActions[0]->isEnabled());          // needs two
        s.setSelection({ byId("a"), byId("b"), byId("c") });
        QVERIFY(m_win->m_gapActions[0]->isEnabled());
        const int steps = m_win->m_doc->undo()->index();
        m_win->setGapOfSelection(Arrange::Axis::Horizontal, 5);
        QCOMPARE(m_win->m_doc->undo()->index() - steps, 1);
        int prevEnd = -1000;
        QList<Node *> order = { byId("a"), byId("b"), byId("c") };
        std::sort(order.begin(), order.end(), [](Node *p, Node *q) { return p->attr("x").toInt() < q->attr("x").toInt(); });
        for (int k = 0; k < order.size(); ++k) {
            if (k) QCOMPARE(order[k]->attr("x").toInt() - prevEnd, 5);
            prevEnd = order[k]->attr("x").toInt() + order[k]->attr("w").toInt();
        }
    }

    void stepAndRepeatMakesCopiesStepByStep()
    {
        loadForProperties("<mui><button id='b1' x='10' y='20' w='30' h='10'>B</button><label id='l' x='0' y='0'>L</label></mui>");
        auto &s = m_win->m_session;
        s.select(byId("b1"));
        const int steps = m_win->m_doc->undo()->index();
        m_win->stepAndRepeat(3, 40, 5);
        QCOMPARE(m_win->m_doc->undo()->index() - steps, 1);
        QCOMPARE(m_win->m_doc->root()->children.size(), 5);                // the original, three copies, and the label
        QStringList xs, ys;
        for (int k = 0; k < 4; ++k) { xs << m_win->m_doc->root()->children[k]->attr("x"); ys << m_win->m_doc->root()->children[k]->attr("y"); }
        QCOMPARE(xs, QStringList({ "10", "50", "90", "130" }));           // in the order of the steps, the last on top
        QCOMPARE(ys, QStringList({ "20", "25", "30", "35" }));
        QCOMPARE(s.selection().size(), 3);                                // the copies are selected
        QVERIFY(!s.selection().contains(byId("b1")));
        QCOMPARE(m_win->m_doc->root()->children[2]->attr("id"), QString("b3"));
        m_win->m_doc->undo()->undo();
        QCOMPARE(m_win->m_doc->root()->children.size(), 2);
    }

    void alignAndSameSizeWriteTheAttributesAsOneUndoStep()
    {
        loadThreeFreeElements();
        auto &s = m_win->m_session;
        s.setSelection({ byId("a"), byId("b"), byId("c") });
        const int steps = m_win->m_doc->undo()->index();
        m_win->m_alignActions[0]->trigger();                       // left
        QCOMPARE(byId("a")->attr("x"), QString("10"));
        QCOMPARE(byId("b")->attr("x"), QString("10"));
        QCOMPARE(byId("c")->attr("x"), QString("10"));
        QCOMPARE(byId("b")->attr("y"), QString("10"));             // y stays
        QCOMPARE(m_win->m_doc->undo()->index() - steps, 1);
        m_win->m_doc->undo()->undo();
        QCOMPARE(byId("b")->attr("x"), QString("100"));
        // Right: the box ends at 160, so a and c move and b stays. The two moves are one step.
        const int before = m_win->m_doc->undo()->index();
        m_win->m_alignActions[2]->trigger();
        QCOMPARE(byId("a")->attr("x"), QString("100"));
        QCOMPARE(byId("c")->attr("x"), QString("80"));
        QCOMPARE(m_win->m_doc->undo()->index() - before, 1);
        m_win->m_doc->undo()->undo();
        QCOMPARE(byId("a")->attr("x"), QString("10"));
        QCOMPARE(byId("c")->attr("x"), QString("10"));
        // Same width takes the primary's, which is the first selected.
        m_win->m_sizeActions[0]->trigger();
        QCOMPARE(byId("b")->attr("w"), QString("60"));
        QCOMPARE(byId("c")->attr("w"), QString("60"));
        QCOMPARE(byId("c")->attr("h"), QString("20"));
        // One element aligns to its parent: the screen.
        s.select(byId("a"));
        m_win->m_alignActions[2]->trigger();                       // right
        m_win->m_canvas->renderNow();
        const DeviceSettings &d = m_win->m_doc->device();
        QCOMPARE(byId("a")->attr("x").toInt() + 60, d.width);
        // Distribute: the middle one lands halfway.
        s.setSelection({ byId("a"), byId("b"), byId("c") });
        Edit::setAttrs(m_win->m_doc, byId("a"), { { "x", QString("0") } }, "t");
        Edit::setAttrs(m_win->m_doc, byId("b"), { { "x", QString("5") } }, "t");
        Edit::setAttrs(m_win->m_doc, byId("c"), { { "x", QString("100") } }, "t");
        m_win->m_canvas->renderNow();
        m_win->m_distributeActions[0]->trigger();
        const int bx = byId("b")->attr("x").toInt();
        QCOMPARE(bx, 50);                                                       // the widths are 60, so the gap is -10: they overlap evenly
    }

    // Drags the element `id` by `dx` design pixels to the right and `dy` down, with the keys `mods` held. The pointer moves in two
    // steps, because a drag only starts after the first move. Leaves the button down, so that a test can read the guides.
    void dragStart(const QString &id, int dx, int dy, Qt::KeyboardModifiers mods = {})
    {
        DesignCanvas *cv = m_win->m_canvas;
        cv->renderNow();                              // after an undo, the frame is old
        const QPoint from = cv->toWidget(cv->rectOf(byId(id))).center();
        QTest::mousePress(cv, Qt::LeftButton, Qt::NoModifier, from);
        for (const QPoint &to : { from + QPoint(2, 2), from + QPoint(dx * cv->m_zoom, dy * cv->m_zoom) }) {
            QMouseEvent ev(QEvent::MouseMove, QPointF(to), cv->mapToGlobal(QPointF(to)), Qt::NoButton, Qt::LeftButton, mods);
            QApplication::sendEvent(cv, &ev);
        }
        dragTo() = from + QPoint(dx * cv->m_zoom, dy * cv->m_zoom);
    }
    static QPoint &dragTo() { static QPoint p; return p; }
    void dragEnd()
    {
        QTest::mouseRelease(m_win->m_canvas, Qt::LeftButton, Qt::NoModifier, dragTo());
    }

    void snapSetUp(int zoom)
    {
        loadThreeFreeElements();                                    // a is 10..70, b is 100..160, both from y = 10
        m_win->m_canvas->setSnapEnabled(true);
        m_win->m_canvas->setZoom(zoom);
        m_win->m_canvas->renderNow();
    }

    void aMovedElementSnapsAndShowsItsGuides()
    {
        snapSetUp(2);
        dragStart("a", 27, 0);                       // the right edge would be at 97, and b starts at 100
        const auto guides = m_win->m_canvas->m_guides;
        QVERIFY(!m_win->m_canvas->m_gaps.isEmpty());
        dragEnd();
        QCOMPARE(byId("a")->attr("x"), QString("40"));                   // 40 + 60 = 100: the edges meet
        QCOMPARE(byId("a")->attr("y"), QString("10"));
        // The guides: a vertical line at 100, and a horizontal one at 25 (a and b are 30 tall and start at 10, so their middles meet).
        bool vertical100 = false, horizontal25 = false;
        for (const Arrange::Guide &g : guides) {
            if (g.vertical && g.pos == 100.0 && !g.center) vertical100 = true;
            if (!g.vertical && g.pos == 25.0 && g.center) horizontal25 = true;
        }
        QVERIFY(vertical100);
        QVERIFY(horizontal25);
        QVERIFY(m_win->m_canvas->m_guides.isEmpty());                    // they go when the drag ends
        QVERIFY(m_win->m_canvas->m_gaps.isEmpty());
        m_win->m_doc->undo()->undo();
        QCOMPARE(byId("a")->attr("x"), QString("10"));
    }

    void altMovesFreelyAndShiftKeepsOneAxis()
    {
        snapSetUp(2);
        dragStart("a", 27, 0, Qt::AltModifier);
        QVERIFY(m_win->m_canvas->m_guides.isEmpty());
        dragEnd();
        QCOMPARE(byId("a")->attr("x"), QString("37"));                  // no snap
        m_win->m_doc->undo()->undo();
        // Shift: the larger move wins, and the other axis stays where it was. Alt keeps the snap out of the numbers.
        dragStart("a", 30, 4, Qt::ShiftModifier | Qt::AltModifier);
        dragEnd();
        QCOMPARE(byId("a")->attr("x"), QString("40"));
        QCOMPARE(byId("a")->attr("y"), QString("10"));
        m_win->m_doc->undo()->undo();
        dragStart("a", 4, 30, Qt::ShiftModifier | Qt::AltModifier);
        dragEnd();
        QCOMPARE(byId("a")->attr("x"), QString("10"));
        QCOMPARE(byId("a")->attr("y"), QString("40"));
    }

    void theSnapReachesSixScreenPixelsWhateverTheZoom()
    {
        // 3 design pixels short of the edge. At zoom 1 the reach is 6, so it snaps. At zoom 4 it is 2, so it doesn't.
        snapSetUp(1);
        dragStart("a", 27, 3, Qt::NoModifier);                          // 3 to the right of 97 is more than the tops: y goes with it
        dragEnd();
        QCOMPARE(byId("a")->attr("x"), QString("40"));
        m_win->m_doc->undo()->undo();
        snapSetUp(4);
        dragStart("a", 27, 0);
        dragEnd();
        QCOMPARE(byId("a")->attr("x"), QString("37"));                  // 3 away: out of reach at this zoom
        m_win->m_doc->undo()->undo();
        dragStart("a", 29, 0);
        dragEnd();
        QCOMPARE(byId("a")->attr("x"), QString("40"));                  // 1 away: in reach
    }

    void snappingOffMovesFreely()
    {
        snapSetUp(2);
        m_win->m_canvas->setSnapEnabled(false);
        dragStart("a", 27, 0);
        QVERIFY(m_win->m_canvas->m_guides.isEmpty());
        dragEnd();
        QCOMPARE(byId("a")->attr("x"), QString("37"));
        QVERIFY(m_win->aSnap->isCheckable());
        m_win->aSnap->setChecked(false);
        QVERIFY(!m_win->m_canvas->snapEnabled());
        m_win->aSnap->setChecked(true);
        QVERIFY(m_win->m_canvas->snapEnabled());
    }

    void theGridSnapsWhileItShowsAndNotWhenItDoesNot()
    {
        XmlResult parsed = XmlIO::parse("<mui><button id='a' x='10' y='10' w='60' h='30'>A</button></mui>");
        QVERIFY(parsed.ok());
        m_win->m_doc->reset(parsed.root.release(), m_win->m_doc->device());
        DesignCanvas *cv = m_win->m_canvas;
        cv->setSnapEnabled(true);
        cv->setZoom(2);
        cv->setGridSize(8);
        cv->setGridShown(false);
        dragStart("a", 13, 11);                                  // the corner would be at 23, 21
        QVERIFY(cv->m_guides.isEmpty());
        dragEnd();
        QCOMPARE(byId("a")->attr("x"), QString("23"));            // no grid, no snap: the screen has nothing else to snap to
        m_win->m_doc->undo()->undo();
        cv->setGridShown(true);
        QVERIFY(!cv->grab().isNull());                            // the dots paint
        dragStart("a", 13, 11);
        bool onGrid = false;
        for (const Arrange::Guide &g : cv->m_guides) onGrid = onGrid || g.grid;
        QVERIFY(onGrid);
        dragEnd();
        QCOMPARE(byId("a")->attr("x"), QString("24"));            // the nearest multiple of 8
        QCOMPARE(byId("a")->attr("y"), QString("24"));
        m_win->m_doc->undo()->undo();
        cv->setGridSize(10);
        dragStart("a", 13, 11);
        dragEnd();
        QCOMPARE(byId("a")->attr("x"), QString("20"));
        QCOMPARE(byId("a")->attr("y"), QString("20"));
        // The actions and the settings keep to the canvas.
        m_win->aGrid->setChecked(false);
        m_win->aGrid->setChecked(true);
        QVERIFY(cv->gridShown());
        m_win->aGrid->setChecked(false);
        QVERIFY(!cv->gridShown());
        m_win->m_gridSizeActions[3]->trigger();                    // 16
        QCOMPARE(cv->gridSize(), 16);
        QCOMPARE(QSettings().value("canvas/gridSize").toInt(), 16);
        m_win->m_gridSizeActions[1]->trigger();
        QCOMPARE(cv->gridSize(), 8);
    }

    // Presses at `from`, moves to `to` in two steps, and releases there.
    void pointerDrag(const QPoint &from, const QPoint &to)
    {
        DesignCanvas *cv = m_win->m_canvas;
        QTest::mousePress(cv, Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(cv, from + (to - from) / 2);
        QTest::mouseMove(cv, to);
        QTest::mouseRelease(cv, Qt::LeftButton, Qt::NoModifier, to);
    }

    void aGuideComesOutOfARulerMovesAndGoesBackIn()
    {
        snapSetUp(2);
        DesignCanvas *cv = m_win->m_canvas;
        cv->setRulersShown(true);
        cv->clearGuides();
        const QPoint o = cv->toWidget(QRect(0, 0, 1, 1)).topLeft();
        // From the left ruler to x = 40: a vertical guide.
        pointerDrag(QPoint(o.x() - 8, o.y() + 100), QPoint(o.x() + 40 * 2, o.y() + 100));
        QCOMPARE(cv->guides().size(), 1);
        QVERIFY(cv->guides()[0].vertical);
        QCOMPARE(cv->guides()[0].pos, 40);
        // From the top ruler to y = 90: a horizontal one.
        pointerDrag(QPoint(o.x() + 200, o.y() - 8), QPoint(o.x() + 200, o.y() + 90 * 2));
        QCOMPARE(cv->guides().size(), 2);
        QVERIFY(!cv->guides()[1].vertical);
        QCOMPARE(cv->guides()[1].pos, 90);
        // Pick the first one up and move it to 46.
        pointerDrag(QPoint(o.x() + 40 * 2, o.y() + 150), QPoint(o.x() + 46 * 2, o.y() + 150));
        QCOMPARE(cv->guides()[0].pos, 46);
        // A press that ends back on the ruler takes it away.
        pointerDrag(QPoint(o.x() + 46 * 2, o.y() + 150), QPoint(o.x() - 8, o.y() + 150));
        QCOMPARE(cv->guides().size(), 1);
        // Nothing of this is in the document or its undo history: guides belong to the screen, and not to the elements.
        QVERIFY(!m_win->m_doc->isModified() || m_win->m_doc->undo()->count() == 0);
        // And the render doesn't draw them, so the export can't have them.
        cv->renderNow();
        const QImage before = cv->m_render.image;
        cv->clearGuides();
        cv->renderNow();
        QCOMPARE(cv->m_render.image, before);
        QCOMPARE(cv->guides().size(), 0);
    }

    void elementsSnapToGuidesAndTheProjectSavesThem()
    {
        XmlResult parsed = XmlIO::parse("<mui><button id='a' x='10' y='100' w='60' h='30'>A</button></mui>");
        QVERIFY(parsed.ok());
        m_win->m_doc->reset(parsed.root.release(), m_win->m_doc->device());
        DesignCanvas *cv = m_win->m_canvas;
        cv->setSnapEnabled(true);
        cv->setGridShown(false);
        cv->setRulersShown(true);
        cv->setZoom(2);
        cv->renderNow();
        const QPoint o = cv->toWidget(QRect(0, 0, 1, 1)).topLeft();
        pointerDrag(QPoint(o.x() - 8, o.y() + 20), QPoint(o.x() + 150 * 2, o.y() + 20));      // a guide at x = 150
        QCOMPARE(cv->guides().size(), 1);
        QCOMPARE(m_win->m_project.guides.value(m_win->m_screen).size(), 1);          // it is in the project, so the project file keeps it
        QVERIFY(m_win->m_project.isModified());
        dragStart("a", 77, 0);                                  // the right edge would be at 147
        dragEnd();
        QCOMPARE(byId("a")->attr("x"), QString("90"));           // 90 + 60 = 150
        m_win->m_doc->undo()->undo();
        cv->clearGuides();
        QVERIFY(m_win->m_project.guides.isEmpty());
        m_win->m_doc->setPath(QString());
        m_win->m_project.close();
    }

    QStringList order(const QString &id = "mui")
    {
        QStringList out;
        Node *parent = id == "mui" ? m_win->m_doc->root() : byId(id);
        for (Node *n : parent->children)
            if (n->isElement()) out << n->attr("id");
        return out;
    }

    void forwardAndBackwardMoveOnePlaceAndKeepSelectionsTogether()
    {
        XmlResult parsed = XmlIO::parse("<mui><button id='a'>A</button><button id='b'>B</button><button id='c'>C</button><button id='d'>D</button></mui>");
        QVERIFY(parsed.ok());
        m_win->m_doc->reset(parsed.root.release(), m_win->m_doc->device());
        auto &s = m_win->m_session;
        s.select(byId("b"));
        QVERIFY(m_win->aForward->isEnabled() && m_win->aBackward->isEnabled());
        QCOMPARE(m_win->aForward->shortcut(), QKeySequence(Qt::CTRL | Qt::Key_BracketRight));
        QCOMPARE(m_win->aBackward->shortcut(), QKeySequence(Qt::CTRL | Qt::Key_BracketLeft));
        const int steps = m_win->m_doc->undo()->index();
        m_win->aForward->trigger();
        QCOMPARE(order(), QStringList({ "a", "c", "b", "d" }));
        QCOMPARE(m_win->m_doc->undo()->index() - steps, 1);
        m_win->aBackward->trigger();
        m_win->aBackward->trigger();
        QCOMPARE(order(), QStringList({ "b", "a", "c", "d" }));
        m_win->aBackward->trigger();                             // at the back already: nothing, and no undo step
        QCOMPARE(order(), QStringList({ "b", "a", "c", "d" }));
        QCOMPARE(m_win->m_doc->undo()->index() - steps, 3);
        // Two together keep their order, and pass the one in front of them.
        s.setSelection({ byId("a"), byId("c") });
        m_win->aForward->trigger();
        QCOMPARE(order(), QStringList({ "b", "d", "a", "c" }));        // the run a, c passed d
        m_win->m_doc->undo()->undo();
        QCOMPARE(order(), QStringList({ "b", "a", "c", "d" }));
        s.setSelection({ byId("a"), byId("b") });
        m_win->aForward->trigger();
        QCOMPARE(order(), QStringList({ "c", "b", "a", "d" }));
    }

    void bringToFrontAndSendToBackKeepTheOrderOfSeveral()
    {
        XmlResult parsed = XmlIO::parse("<mui><button id='a'>A</button><button id='b'>B</button><button id='c'>C</button><button id='d'>D</button></mui>");
        QVERIFY(parsed.ok());
        m_win->m_doc->reset(parsed.root.release(), m_win->m_doc->device());
        m_win->m_session.setSelection({ byId("b"), byId("a") });
        m_win->aFront->trigger();
        QCOMPARE(order(), QStringList({ "c", "d", "a", "b" }));         // a and b are last, and a is still before b
        m_win->m_doc->undo()->undo();
        QCOMPARE(order(), QStringList({ "a", "b", "c", "d" }));
        m_win->m_session.setSelection({ byId("c"), byId("d") });
        m_win->aBack->trigger();
        QCOMPARE(order(), QStringList({ "c", "d", "a", "b" }));
    }

    void resizingSnapsTheEdgeThatMoves()
    {
        snapSetUp(2);
        m_win->m_session.select(byId("a"));
        const QRect w = m_win->m_canvas->toWidget(m_win->m_canvas->rectOf(byId("a")));
        const QPoint grip(w.right() + 1, w.center().y());                // the middle of the right handle
        QTest::mousePress(m_win->m_canvas, Qt::LeftButton, Qt::NoModifier, grip);
        QTest::mouseMove(m_win->m_canvas, grip + QPoint(4, 0));
        QTest::mouseMove(m_win->m_canvas, grip + QPoint(2 * 27, 0));      // the right edge would be at 97
        QVERIFY(!m_win->m_canvas->m_guides.isEmpty());
        QTest::mouseRelease(m_win->m_canvas, Qt::LeftButton, Qt::NoModifier, grip + QPoint(2 * 27, 0));
        QCOMPARE(byId("a")->attr("w"), QString("90"));                   // 10 + 90 = 100
        QCOMPARE(byId("a")->attr("x"), QString("10"));
    }

    void severalSnapAsOneBox()
    {
        snapSetUp(2);
        m_win->m_session.setSelection({ byId("a"), byId("c") });         // a is 10..70, c is 10..90: the box ends at 90
        dragStart("a", 7, 0);                                            // 97 would be its right edge, but 90 + 7 is 7 short of b
        dragEnd();
        QCOMPARE(byId("a")->attr("x"), QString("20"));                   // the box's right edge goes to b's left edge, 100
        QCOMPARE(byId("c")->attr("x"), QString("20"));
    }

    void arrowsMoveAChildOfARowAlongItAndAChildOfAGridByCell()
    {
        XmlResult parsed = XmlIO::parse("<mui><row id='row' x='0' y='0' w='300' h='40'><button id='a'>A</button><button id='b'>B</button><button id='c'>C</button></row>"
                                        "<column id='col' x='0' y='60' w='80' h='100'><label id='p'>P</label><label id='q'>Q</label></column>"
                                        "<grid id='grd' x='100' y='60' w='200' h='100' rows='40,40' cols='1fr,1fr,1fr'>"
                                        "<button id='g' row='0' col='0'>G</button></grid></mui>");
        QVERIFY(parsed.ok());
        m_win->m_doc->reset(parsed.root.release(), m_win->m_doc->device());
        DesignCanvas *cv = m_win->m_canvas;
        auto &s = m_win->m_session;
        s.select(byId("b"));
        QTest::keyClick(cv, Qt::Key_Right);
        QCOMPARE(order("row"), QStringList({ "a", "c", "b" }));
        QTest::keyClick(cv, Qt::Key_Right);                        // at the end already
        QCOMPARE(order("row"), QStringList({ "a", "c", "b" }));
        QTest::keyClick(cv, Qt::Key_Up);                           // across a row: nothing
        QCOMPARE(order("row"), QStringList({ "a", "c", "b" }));
        QTest::keyClick(cv, Qt::Key_Left);
        QTest::keyClick(cv, Qt::Key_Left);
        QCOMPARE(order("row"), QStringList({ "b", "a", "c" }));
        QVERIFY(!byId("b")->has("x") && !byId("b")->has("y"));
        // A column: Up and Down.
        s.select(byId("p"));
        QTest::keyClick(cv, Qt::Key_Right);
        QCOMPARE(order("col"), QStringList({ "p", "q" }));
        QTest::keyClick(cv, Qt::Key_Down);
        QCOMPARE(order("col"), QStringList({ "q", "p" }));
        // A grid: a cell at a time, kept inside the tracks that the grid names (2 rows, 3 columns).
        s.select(byId("g"));
        QTest::keyClick(cv, Qt::Key_Right);
        QTest::keyClick(cv, Qt::Key_Down);
        QCOMPARE(byId("g")->attr("col"), QString("1"));
        QCOMPARE(byId("g")->attr("row"), QString("1"));
        QTest::keyClick(cv, Qt::Key_Down);                         // the last row
        QTest::keyClick(cv, Qt::Key_Right, Qt::ShiftModifier);
        QTest::keyClick(cv, Qt::Key_Right);
        QCOMPARE(byId("g")->attr("row"), QString("1"));
        QCOMPARE(byId("g")->attr("col"), QString("2"));
        QTest::keyClick(cv, Qt::Key_Left);
        QTest::keyClick(cv, Qt::Key_Left);
        QTest::keyClick(cv, Qt::Key_Left);
        QCOMPARE(byId("g")->attr("col"), QString("0"));
        // Ctrl and an arrow change the span.
        QTest::keyClick(cv, Qt::Key_Right, Qt::ControlModifier);
        QCOMPARE(byId("g")->attr("col-span"), QString("2"));
        QTest::keyClick(cv, Qt::Key_Left, Qt::ControlModifier);
        QVERIFY(!byId("g")->has("col-span"));                      // 1 is the default, so the attribute goes
    }

    void ctrlArrowsResizeAFreeElement()
    {
        loadThreeFreeElements();
        DesignCanvas *cv = m_win->m_canvas;
        m_win->m_session.select(byId("a"));
        QTest::keyClick(cv, Qt::Key_Right, Qt::ControlModifier);
        QTest::keyClick(cv, Qt::Key_Down, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(byId("a")->attr("w"), QString("61"));
        QCOMPARE(byId("a")->attr("h"), QString("40"));
        QCOMPARE(byId("a")->attr("x"), QString("10"));
        QTest::keyClick(cv, Qt::Key_Left, Qt::ControlModifier);
        QCOMPARE(byId("a")->attr("w"), QString("60"));
    }

    void alignAndDistributeOnLayoutChildrenWriteTheContainer()
    {
        XmlResult parsed = XmlIO::parse("<mui><row id='row' x='0' y='0' w='300' h='40'><button id='a'>A</button><button id='b'>B</button></row>"
                                        "<column id='col' x='0' y='60' w='80' h='100'><label id='p'>P</label></column>"
                                        "<grid id='grd' x='100' y='60' w='200' h='100' rows='40,40' cols='1fr,1fr'>"
                                        "<button id='g' row='0' col='0'>G</button><button id='h' row='1' col='1' cell='bottom'>H</button><button id='k'>K</button></grid></mui>");
        QVERIFY(parsed.ok());
        m_win->m_doc->reset(parsed.root.release(), m_win->m_doc->device());
        auto &s = m_win->m_session;
        s.select(byId("a"));
        m_win->m_alignActions[2]->trigger();                       // right: along a row, so justify
        QCOMPARE(byId("row")->attr("justify"), QString("end"));
        m_win->m_alignActions[4]->trigger();                       // middle: across a row, so align
        QCOMPARE(byId("row")->attr("align"), QString("center"));
        m_win->m_distributeActions[0]->trigger();
        QCOMPARE(byId("row")->attr("justify"), QString("between"));
        QVERIFY(!byId("a")->has("x"));                              // the child is not touched
        m_win->m_doc->undo()->undo();
        QCOMPARE(byId("row")->attr("justify"), QString("end"));
        s.select(byId("p"));
        m_win->m_alignActions[0]->trigger();                       // left: across a column
        QCOMPARE(byId("col")->attr("align"), QString("start"));
        QVERIFY(!m_win->m_distributeActions[0]->isEnabled() && m_win->m_distributeActions[1]->isEnabled());
        // A grid: each selected child gets its own cell value, and keeps the other axis.
        s.setSelection({ byId("g"), byId("h") });
        const int before = m_win->m_doc->undo()->index();
        m_win->m_alignActions[2]->trigger();                       // right
        QCOMPARE(byId("g")->attr("cell"), QString("right"));
        QCOMPARE(byId("h")->attr("cell"), QString("bottom-right"));
        QCOMPARE(m_win->m_doc->undo()->index() - before, 1);
        QVERIFY(!m_win->m_distributeActions[0]->isEnabled() && !m_win->m_distributeActions[1]->isEnabled());
        // A child with no row and no col isn't placed by the runtime, and `cell` does nothing for it. Align writes both, as 0.
        QVERIFY(!byId("k")->has("row"));
        s.select(byId("k"));
        m_win->m_alignActions[0]->trigger();
        QCOMPARE(byId("k")->attr("row"), QString("0"));
        QCOMPARE(byId("k")->attr("col"), QString("0"));
        QCOMPARE(byId("k")->attr("cell"), QString("left"));
        QCOMPARE(byId("h")->attr("row"), QString("1"));              // a child that has them keeps them
    }

    void resizingAChildOfARowChangesOnlyItsSize()
    {
        loadLayoutScreen();
        DesignCanvas *cv = m_win->m_canvas;
        m_win->m_session.select(byId("b"));
        const QRect b = cv->rectOf(byId("b"));
        const QRect w = cv->toWidget(b);
        const QPoint grip = QPoint(w.right(), w.center().y());        // the middle of the right edge
        QTest::mousePress(cv, Qt::LeftButton, Qt::NoModifier, grip);
        QTest::mouseMove(cv, grip + QPoint(20, 0));
        QTest::mouseRelease(cv, Qt::LeftButton, Qt::NoModifier, grip + QPoint(20, 0));
        const int grown = 60 + int(std::lround(20.0 / cv->m_zoom));        // the pointer moved 20 widget pixels
        QCOMPARE(byId("b")->attr("w"), QString::number(grown));
        QVERIFY(!byId("b")->has("x") && !byId("b")->has("y"));
        cv->renderNow();
        QCOMPARE(cv->rectOf(byId("b")).width(), grown);
        QVERIFY(cv->rectOf(byId("c")).left() > cv->rectOf(byId("b")).right());      // the next one made room
    }

    void aDropIntoAColumnGoesWhereThePointerIs()
    {
        XmlResult parsed = XmlIO::parse("<mui><column id='col' x='10' y='10' w='200' h='200' gap='4'>"
            "<button id='a' w='80' h='30'>A</button><button id='b' w='80' h='30'>B</button></column></mui>");
        QVERIFY(parsed.ok());
        m_win->m_doc->reset(parsed.root.release(), m_win->m_doc->device());
        DesignCanvas *cv = m_win->m_canvas;
        cv->renderNow();
        const QRect a = cv->rectOf(byId("a")), b = cv->rectOf(byId("b"));
        QRect marker;
        Node *col = byId("col");
        // Above the middle of B, it goes before B. Below the last one, it goes at the end.
        QCOMPARE(cv->insertionIndex(col, QPoint(a.center().x(), b.top() + 2), nullptr, &marker), 1);
        QCOMPARE(marker.width(), col->tag == "column" ? cv->rectOf(col).width() : 0);
        QCOMPARE(cv->insertionIndex(col, QPoint(a.center().x(), b.bottom() + 20), nullptr, nullptr), 2);
        QCOMPARE(cv->insertionIndex(col, QPoint(a.center().x(), a.top() + 1), nullptr, nullptr), 0);

        // The element that Studio adds there has no x and y, and is in that place.
        Node *n = Edit::add(m_win->m_doc, col, "label", QPoint(5, 5), 1);
        QVERIFY(n);
        QCOMPARE(ids(col), QStringList({ "a", n->attr("id"), "b" }));
        QVERIFY(!n->has("x") && !n->has("y"));
        Node *free = Edit::add(m_win->m_doc, m_win->m_doc->root(), "label", QPoint(5, 5));
        QVERIFY(free->has("x") && free->has("y"));
    }

    void thePropertyGridOffersTheLayoutOfAChild()
    {
        loadLayoutScreen();
        auto labels = [&](Node *n) {
            m_win->m_session.select(n);
            QStringList out;
            QTreeWidget *tree = m_win->findChild<QTreeWidget *>("propertyTree");
            if (!tree) { out << "no tree"; return out; }
            std::function<void(QTreeWidgetItem *)> walk = [&](QTreeWidgetItem *i) { out << i->text(0); for (int k = 0; k < i->childCount(); ++k) walk(i->child(k)); };
            for (int k = 0; k < tree->topLevelItemCount(); ++k) walk(tree->topLevelItem(k));
            return out;
        };
        const QStringList inRow = labels(byId("a"));
        QVERIFY2(!inRow.contains("no tree"), "the property grid has no tree named propertyTree");
        QVERIFY(inRow.contains("Grow") && inRow.contains("Margin") && inRow.contains("Align self"));
        QVERIFY(!inRow.contains("Left") && !inRow.contains("Top") && inRow.contains("Width"));
        const QStringList row = labels(byId("row"));
        QVERIFY(row.contains("Gap") && row.contains("Along") && row.contains("Fit content"));
        const QStringList free = labels(byId("f"));
        QVERIFY(free.contains("Left") && !free.contains("Grow"));
    }

    // ---- style rules in the window

    void styleRulesAreEditedAndDrawnByTheCanvas()
    {
        XmlResult parsed = XmlIO::parse("<mui><button id='b' x='20' y='20' w='100' h='40' class='hot'>Go</button></mui>");
        QVERIFY(parsed.ok());
        m_win->m_doc->reset(parsed.root.release(), m_win->m_doc->device());
        DesignCanvas *cv = m_win->m_canvas;
        cv->renderNow();
        const QPoint inside = cv->rectOf(byId("b")).topLeft() + QPoint(4, 4);
        const QRgb plain = cv->m_render.image.pixel(inside.x(), inside.y());

        // A screen without rules offers to add them. They go first in the document.
        StylePanel *panel = m_win->m_stylePanel;
        auto *add = panel->findChild<QPushButton *>("addStyle");
        QVERIFY(add);
        QTest::mouseClick(add, Qt::LeftButton);
        Node *style = panel->style();
        QVERIFY(style && style->tag == "style");
        QCOMPARE(m_win->m_doc->root()->children[0], style);

        // Typing changes the document as an undoable step, and the canvas draws the class.
        panel->editor()->setPlainText(".hot { bg: #FF0000 }");
        QCOMPARE(style->text, QString(".hot { bg: #FF0000 }"));
        cv->renderNow();
        const QRgb hot = cv->m_render.image.pixel(inside.x(), inside.y());
        QVERIFY2(hot != plain && qRed(hot) > 200 && qGreen(hot) < 60, qPrintable(QString::number(hot, 16)));

        // A rule that the runtime would skip is named.
        panel->editor()->setPlainText("buton { radius: 4 }\n.hot { size: 3 }");
        panel->checkNow();
        QVERIFY2(panel->problemText().contains("Line 1: “buton” isn't a tag"), qPrintable(panel->problemText()));
        QVERIFY2(panel->problemText().contains("Line 2: A rule can't set “size”"), qPrintable(panel->problemText()));

        // Undo takes the typing back (edits in a moment collapse into one step), and the panel follows. Redo brings it again.
        m_win->m_doc->undo()->undo();
        QCOMPARE(panel->editor()->toPlainText(), QString());
        m_win->m_doc->undo()->redo();
        QCOMPARE(panel->editor()->toPlainText(), QString("buton { radius: 4 }\n.hot { size: 3 }"));
        // The property grid offers the class, and the style element has no properties of its own.
        QVERIFY(Schema::property("button", "class"));
        QVERIFY(Schema::propertiesFor("style").isEmpty());
    }

    // What the board's target leaves out cannot be designed: the Toolbox, the Inspector, and the style rules all say so.
    void theTargetKeepsTheDesignerInsideTheBoard()
    {
        loadForProperties("<mui><panel id='p' x='5' y='5' w='80' h='40' shadow='4'/></mui>");
        auto *toolbox = m_win->m_toolbox;
        const auto itemOf = [&](const QString &tag) -> QTreeWidgetItem * {
            QTreeWidgetItem *found = nullptr;
            std::function<void(QTreeWidgetItem *)> walk = [&](QTreeWidgetItem *it) {
                if (it->data(0, Qt::UserRole).toString() == tag) found = it;
                for (int k = 0; k < it->childCount(); ++k) walk(it->child(k));
            };
            for (int k = 0; k < toolbox->topLevelItemCount(); ++k) walk(toolbox->topLevelItem(k));
            return found;
        };
        QVERIFY(itemOf("chart") && itemOf("chart")->flags().testFlag(Qt::ItemIsEnabled));
        m_win->m_session.select(byId("p"));
        QVERIFY(propertyEditor("Shadow blur"));
        // Turn the chart and the shadow off for the board.
        m_win->m_project.edit("Target", [](Project &p) {
            p.target = Targets::withTag(p.target, "chart", false);
            p.target = Targets::withSwitch(p.target, "MUI_CFG_SHADOW", false);
        });
        QVERIFY(!itemOf("chart")->flags().testFlag(Qt::ItemIsEnabled));
        QVERIFY(itemOf("chart")->toolTip(0).contains("chart"));
        QVERIFY(itemOf("label")->flags().testFlag(Qt::ItemIsEnabled));
        // Adding it does nothing, and says why.
        const int before = int(m_win->m_doc->root()->children.size());
        m_win->addElement("chart");
        QCOMPARE(int(m_win->m_doc->root()->children.size()), before);
        // The Inspector has no row for the shadow. The file keeps the value.
        m_win->m_session.select(nullptr);
        m_win->m_session.select(byId("p"));
        QVERIFY(!propertyEditor("Shadow blur"));
        QCOMPARE(byId("p")->attr("shadow"), QString("4"));
        // A style rule that sets it is a problem.
        auto *panel = m_win->m_stylePanel;
        auto *add = panel->findChild<QPushButton *>("addStyle");
        QVERIFY(add);
        QTest::mouseClick(add, Qt::LeftButton);
        panel->editor()->setPlainText(".x { shadow: 3; radius: 2 }");
        panel->checkNow();
        QVERIFY2(panel->problemText().contains("leaves out MUI_CFG_SHADOW"), qPrintable(panel->problemText()));
        // Back to Full: all of it returns.
        m_win->m_project.edit("Target", [](Project &p) { p.target = TargetProfile(); });
        QVERIFY(itemOf("chart")->flags().testFlag(Qt::ItemIsEnabled));
    }

    void theClassPropertyCompletesTheNamesOfTheScreensRules()
    {
        XmlResult parsed = XmlIO::parse("<mui><style>.hot { bg: red } .cold, .calm { bg: blue } button { radius: 2 }</style>"
                                        "<button id='b' x='5' y='5' w='60' h='30'>Go</button></mui>");
        QVERIFY(parsed.ok());
        m_win->m_doc->reset(parsed.root.release(), m_win->m_doc->device());
        m_win->m_session.select(byId("b"));
        QTreeWidget *tree = m_win->findChild<QTreeWidget *>("propertyTree");
        QVERIFY(tree);
        QLineEdit *edit = nullptr;
        std::function<void(QTreeWidgetItem *)> walk = [&](QTreeWidgetItem *i) {
            if (i->text(0) == "Class") edit = tree->itemWidget(i, 1)->findChild<QLineEdit *>();
            for (int k = 0; k < i->childCount(); ++k) walk(i->child(k));
        };
        for (int k = 0; k < tree->topLevelItemCount(); ++k) walk(tree->topLevelItem(k));
        QVERIFY2(edit && edit->completer(), "the Class property has no completer");
        auto *completer = edit->completer();
        auto *model = qobject_cast<QStringListModel *>(completer->model());
        QVERIFY(model);
        QCOMPARE(model->stringList(), QStringList({ "calm", "cold", "hot" }));      // sorted, with no tag rule

        // It completes the last word, and keeps the words before it.
        edit->setText("hot c");
        QCOMPARE(completer->splitPath("hot c"), QStringList({ "c" }));
        completer->setCompletionPrefix("c");
        QCOMPARE(completer->completionCount(), 2);
        QCOMPARE(completer->pathFromIndex(completer->completionModel()->index(1, 0)), QString("hot cold"));

        // A new rule shows in the list at once.
        m_win->m_doc->setText(byId("b")->parent->children[0], ".hot { bg: red } .warm { bg: orange }");
        QCOMPARE(model->stringList(), QStringList({ "hot", "warm" }));
    }

    // The editor widget of the property row with this label, for the element that is selected.
    QWidget *propertyEditor(const QString &label)
    {
        QTreeWidget *tree = m_win->findChild<QTreeWidget *>("propertyTree");
        QWidget *found = nullptr;
        std::function<void(QTreeWidgetItem *)> walk = [&](QTreeWidgetItem *item) {
            if (item->text(0) == label && tree->itemWidget(item, 1)) found = tree->itemWidget(item, 1)->layout()->itemAt(0)->widget();
            for (int k = 0; k < item->childCount(); ++k) walk(item->child(k));
        };
        for (int k = 0; k < tree->topLevelItemCount(); ++k) walk(tree->topLevelItem(k));
        return found;
    }

    void loadForProperties(const QByteArray &xml)
    {
        XmlResult parsed = XmlIO::parse(xml);
        QVERIFY(parsed.ok());
        m_win->m_doc->reset(parsed.root.release(), m_win->m_doc->device());
    }

    // The project is the default: the Open dialog lists projects first, and a name without the suffix gets it.
    void theProjectIsTheDefaultFormat()
    {
        const QStringList filters = MainWindow::openFilter().split(";;");
        QCOMPARE(filters.size(), 2);                               // projects, and all files: a screen is imported
        QVERIFY(filters[0].contains("*.muiproj"));
        QVERIFY(!filters.join(' ').contains("*.screen"));
        QCOMPARE(MainWindow::withProjectSuffix("demo"), QString("demo.muiproj"));
        QCOMPARE(MainWindow::withProjectSuffix("demo.muiproj"), QString("demo.muiproj"));
        QCOMPARE(MainWindow::withProjectSuffix("DEMO.MUIPROJ"), QString("DEMO.MUIPROJ"));
        QCOMPARE(MainWindow::withProjectSuffix("demo.screen"), QString("demo.screen.muiproj"));      // a screen's name isn't a project's
    }

    // New makes a project with one screen and the global script. It has no folder of yours until you save it.
    void aNewProjectIsUntitledUntilItIsSaved()
    {
        m_win->newProject();
        QVERIFY(m_win->isUntitled());
        QVERIFY(m_win->m_project.isOpen());
        QCOMPARE(m_win->m_project.screens, QStringList({ "main" }));
        QCOMPARE(m_win->m_project.globalScript, QString("global.muis"));
        QVERIFY(QFile::exists(m_win->m_project.resolve("global.muis")));
        QCOMPARE(m_win->m_tabs->count(), 1);
        QVERIFY(!m_win->m_tabs->tabsClosable());                    // a project always shows a screen
        m_win->closeTab(0);
        QCOMPARE(m_win->m_tabs->count(), 1);
        m_win->newProject();                                        // untouched, so nothing is asked
        QCOMPARE(m_asked, 0);

        Node *e = Edit::add(m_win->m_doc, m_win->m_doc->root(), "button", QPoint(10, 10));
        QVERIFY(e);
        const quint64 uid = e->uid;
        Document *shown = m_win->m_doc;
        m_answers = { QMessageBox::Cancel };
        m_win->newProject();                                        // work is not dropped without a question
        QCOMPARE(m_asked, 1);
        QCOMPARE(m_win->m_doc, shown);

        QTemporaryDir dir;
        const QString proj = dir.filePath("fresh.muiproj");
        QVERIFY(m_win->saveProjectTo(proj));
        QVERIFY(!m_win->isUntitled());
        QCOMPARE(m_win->m_doc, shown);                              // the same Document, so Undo goes on
        QVERIFY(m_win->m_doc->find(uid));
        QVERIFY(m_win->m_doc->undo()->canUndo());
        QVERIFY(!m_win->m_doc->isModified());
        QVERIFY(!QFileInfo::exists(dir.filePath("main.screen")));       // the screen is in the project file
        QVERIFY(QFileInfo::exists(dir.filePath("global.muis")));
        Project p;
        QString err;
        QVERIFY2(p.load(proj, &err), qPrintable(err));
        QCOMPARE(p.name(), QString("fresh"));
        QCOMPARE(p.screens, QStringList({ "main" }));
        QCOMPARE(p.globalScript, QString("global.muis"));

        // Save As copies the project. A folder with other files of the same names is left alone.
        QTemporaryDir other;
        QVERIFY(m_win->saveProjectTo(other.filePath("copy.muiproj")));
        QCOMPARE(m_win->m_project.name(), QString("copy"));
        QVERIFY(QFileInfo::exists(proj));
    }

    // The lists of the Output tab are the memories of the Memories tab, as you edit them.
    void theOutputListsFollowTheMemories()
    {
        Project p;
        p.create(m_dir->filePath("mem.muiproj"), "mem");
        p.bundle.memory = "qspi";
        Resource res;
        res.name = "logo";
        res.memory = "qspi";
        p.resources << res;
        ProjectPropertiesDialog dialog(&p, 2);
        auto *table = dialog.findChild<QTableWidget *>("memoryTable");
        auto *bundle = dialog.findChild<QComboBox *>("bundleMemory");
        auto *fonts = dialog.findChild<QComboBox *>("sectionMemory2");
        QVERIFY(table && bundle && fonts);
        const auto names = [](QComboBox *c) { QStringList l; for (int k = 1; k < c->count(); ++k) l << c->itemText(k); return l; };
        table->item(0, 0)->setText("qspi0");                           // a new name: the choices follow it
        QCOMPARE(names(fonts), QStringList({ "qspi0" }));
        QCOMPARE(bundle->currentText(), QString("qspi0"));
        for (QPushButton *b : dialog.findChildren<QPushButton *>())
            if (b->text() == "Add Memory") b->click();
        table->item(1, 0)->setText("qspi1");
        QCOMPARE(names(fonts), QStringList({ "qspi0", "qspi1" }));
        fonts->setCurrentIndex(fonts->findData("qspi1"));
        QCOMPARE(bundle->currentText(), QString("qspi0"));
        table->selectRow(1);
        for (QPushButton *b : dialog.findChildren<QPushButton *>())
            if (b->text() == "Remove") b->click();
        QCOMPARE(names(fonts), QStringList({ "qspi0" }));
        QCOMPARE(fonts->currentIndex(), 0);                            // gone, so back to the bundle memory
        dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        QCOMPARE(p.bundle.memory, QString("qspi0"));
        QCOMPARE(p.resources[0].memory, QString("qspi0"));             // the resource follows its memory
    }

    // The Display tab has the switch for float, which is on, and the project keeps what you choose.
    void theDisplayTabHasTheFloatSwitch()
    {
        Project p;
        p.create(m_dir->filePath("fl.muiproj"), "fl");
        ProjectPropertiesDialog dialog(&p, 0);
        auto *box = dialog.findChild<QCheckBox *>("scriptFloat");
        QVERIFY(box);
        QVERIFY(box->isChecked() && !p.noFloat);
        box->setChecked(false);
        dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        QVERIFY(p.noFloat);
        ProjectPropertiesDialog again(&p, 0);
        QVERIFY(!again.findChild<QCheckBox *>("scriptFloat")->isChecked());
    }

    // The Target tab: a preset, a checklist with what each item saves, limits, and what the project uses that is off.
    void theTargetTabSetsWhatTheBoardSupports()
    {
        Project p;
        p.create(m_dir->filePath("tg.muiproj"), "tg");
        p.screens = QStringList{ "a" };
        p.screenText.insert("a", "<mui><chart/></mui>");
        ProjectPropertiesDialog dialog(&p, 3);
        auto *tree = dialog.findChild<QTreeWidget *>("targetTree");
        auto *preset = dialog.findChild<QComboBox *>("targetPreset");
        auto *note = dialog.findChild<QLabel *>("targetNote");
        QVERIFY(tree && preset && note);
        const auto rowOf = [&](const QString &key) -> QTreeWidgetItem * {
            QTreeWidgetItem *found = nullptr;
            for (int g = 0; g < tree->topLevelItemCount(); ++g)
                for (int k = 0; k < tree->topLevelItem(g)->childCount(); ++k)
                    if (tree->topLevelItem(g)->child(k)->data(0, Qt::UserRole).toString() == key) found = tree->topLevelItem(g)->child(k);
            return found;
        };
        QVERIFY(rowOf("chart") && rowOf("chart")->checkState(0) == Qt::Checked);
        QVERIFY(rowOf("chart")->text(1).contains("bytes"));                         // what leaving it out saves
        QVERIFY(note->text().contains("saves about 0 bytes"));
        // Unchecking the chart saves flash and, since the screen uses one, the note names the problem.
        rowOf("chart")->setCheckState(0, Qt::Unchecked);
        QVERIFY(note->text().contains("a uses <chart>"));
        QVERIFY(!note->text().contains("saves about 0 bytes"));
        QCOMPARE(preset->currentText(), QString("Custom"));
        // A preset turns off a whole set, and a checked row that another one needs follows it.
        preset->setCurrentIndex(preset->findData("standard"));
        emit preset->activated(preset->currentIndex());
        QVERIFY(rowOf("textarea")->checkState(0) == Qt::Unchecked);
        QVERIFY(rowOf("label")->checkState(0) == Qt::Checked);
        QVERIFY(rowOf("MUI_CFG_BORDER")->checkState(0) == Qt::Checked);
        // A preset says what the runtime measured for it. Your own profile says that its sizes are estimates.
        auto *presetNote = dialog.findChild<QLabel *>("presetNote");
        Targets::Preset standard;
        for (const Targets::Preset &pr : Targets::presets()) if (pr.name == "standard") standard = pr;
        QVERIFY2(presetNote->text().contains(QString::number(standard.flash) + " bytes of flash") && presetNote->text().contains(QString::number(standard.ram) + " bytes of RAM") && standard.flash > 0, qPrintable(presetNote->text()));
        // The float row and the Display tab's box are one setting.
        QVERIFY(rowOf("MUI_SC_FLOAT")->checkState(0) == Qt::Unchecked);
        QVERIFY(!dialog.findChild<QCheckBox *>("scriptFloat")->isChecked());
        // The memory profile sets the five features, and a row that you change is kept as yours.
        auto *profile = dialog.findChild<QComboBox *>("targetMemoryProfile");
        QVERIFY(profile && profile->currentData().toString() == "standard");
        QCOMPARE(dialog.findChild<QComboBox *>("memMode:screen")->currentData().toString(), QString("alloc"));
        QCOMPARE(dialog.findChild<QComboBox *>("memMode:display")->currentData().toString(), QString("static"));
        profile->setCurrentIndex(profile->findData("constrained"));
        emit profile->activated(profile->currentIndex());
        QCOMPARE(dialog.findChild<QComboBox *>("memMode:screen")->currentData().toString(), QString("static"));
        auto *screenMode = dialog.findChild<QComboBox *>("memMode:image");
        screenMode->setCurrentIndex(screenMode->findData("alloc"));
        dialog.findChild<QSpinBox *>("memSize:display")->setValue(5120);
        // The runtime's limits are in a table with the default, and a value that you set is saved with the profile.
        auto *timers = dialog.findChild<QSpinBox *>("limit:MUI_RT_TIMER_MAX");
        QVERIFY(timers && dialog.findChild<QTableWidget *>("limitTable")->rowCount() >= 20);
        timers->setValue(4);
        // Limits are numbers, and Ok writes the profile into the project, as one undo step.
        dialog.findChild<QSpinBox *>("limitScreens")->setValue(3);
        const int steps = p.undo()->index();
        dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        QCOMPARE(p.undo()->index() - steps, 1);
        QCOMPARE(p.target.preset, QString("standard"));
        QCOMPARE(p.target.limits.value("screens"), 3);
        QCOMPARE(p.target.limits.value("MUI_RT_TIMER_MAX"), 4);
        QCOMPARE(p.target.memProfile, QString("constrained"));
        QCOMPARE(p.target.memMode.value("image"), QString("alloc"));
        QCOMPARE(p.target.memMode.size(), 1);
        QCOMPARE(p.target.memSize.value("display"), 5120);
        QVERIFY(p.noFloat && !Targets::tagAllowed(p.target, "textarea"));
        p.undo()->undo();
        QVERIFY(p.target.isFull() && !p.noFloat);
        // It opens as it was saved.
        p.edit("Target", [](Project &x) { x.target = Targets::preset("standard"); });
        ProjectPropertiesDialog again(&p, 3);
        QCOMPARE(again.findChild<QComboBox *>("targetPreset")->currentText(), QString("Standard"));
    }

    // "Match my firmware" reads a config header into the Target tab, and leaves the file alone.
    void theTargetTabMatchesAFirmwareHeader()
    {
        Project p;
        p.create(m_dir->filePath("mf.muiproj"), "mf");
        const QString path = m_dir->filePath("firmware_config.h");
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        const QByteArray original = "#define MUI_USE_CHART 0\n#define MUI_USE_ARC 0\n#define MUI_CFG_SHADOW 0\n#define MUI_SC_FLOAT 0\n";
        f.write(original);
        f.close();
        ProjectPropertiesDialog dialog(&p, 3);
        QVERIFY(dialog.importFirmware(path));
        auto *tree = dialog.findChild<QTreeWidget *>("targetTree");
        const auto rowOf = [&](const QString &key) -> QTreeWidgetItem * {
            QTreeWidgetItem *found = nullptr;
            for (int g = 0; g < tree->topLevelItemCount(); ++g)
                for (int k = 0; k < tree->topLevelItem(g)->childCount(); ++k)
                    if (tree->topLevelItem(g)->child(k)->data(0, Qt::UserRole).toString() == key) found = tree->topLevelItem(g)->child(k);
            return found;
        };
        QVERIFY(rowOf("chart")->checkState(0) == Qt::Unchecked && rowOf("arc")->checkState(0) == Qt::Unchecked);
        QVERIFY(rowOf("label")->checkState(0) == Qt::Checked);
        QVERIFY(rowOf("MUI_CFG_SHADOW")->checkState(0) == Qt::Unchecked);
        QVERIFY(!dialog.findChild<QCheckBox *>("scriptFloat")->isChecked());
        QVERIFY(dialog.findChild<QLabel *>("targetNote")->text().contains("Matched firmware_config.h"));
        QCOMPARE(dialog.findChild<QComboBox *>("targetPreset")->currentText(), QString("Custom"));
        // A file that sets none of it changes nothing, and says so. The firmware's file is as it was.
        const QString other = m_dir->filePath("main.c");
        QFile g(other);
        QVERIFY(g.open(QIODevice::WriteOnly));
        g.write("int main(void) { return 0; }");
        g.close();
        QVERIFY(!dialog.importFirmware(other));
        QVERIFY(rowOf("chart")->checkState(0) == Qt::Unchecked);
        QVERIFY(dialog.findChild<QLabel *>("targetNote")->text().contains("sets none"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), original);
        dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        QVERIFY(p.noFloat && p.target.offTags.contains("chart") && p.target.offSwitches.contains("MUI_CFG_SHADOW"));
    }

    // A template is made in the tree, designed on the canvas like a screen, and deleted and brought back.
    void aTemplateIsDesignedOnTheCanvas()
    {
        const QString row = Project::templateKey("Row");
        m_win->m_project.edit("Add template", [&](Project &p) {
            p.templates << row;
            p.screenText.insert(row, Project::blankTemplate());
        });
        QTreeWidgetItem *item = m_win->m_explorer->screenItem(row);
        QVERIFY(item);
        QCOMPARE(item->text(0), QString("Row"));
        m_win->openScreen(row);
        QCOMPARE(m_win->m_doc->path(), row);
        QCOMPARE(m_win->m_tabs->tabText(m_win->m_tabs->currentIndex()), QString("Row"));
        QVERIFY(m_win->renameScreen(row, Project::templateKey("Item")));
        QCOMPARE(m_win->m_doc->path(), QString("#Item"));
        const QString copy = m_win->duplicateScreen("#Item");
        QCOMPARE(copy, QString("#Item2"));
        emit m_win->m_explorer->removeScreen(copy);
        QCOMPARE(m_win->m_project.templates, QStringList{ "#Item" });
        QVERIFY(!m_win->m_docs.contains(copy));
        m_win->m_project.undo()->undo();
        QCOMPARE(m_win->m_project.templates, (QStringList{ "#Item", "#Item2" }));
        for (Document *d : m_win->m_docs) d->markSaved();
    }

    // goto is a list of the screens of the project (their names), with (none), and a name that isn't a screen stays, marked.
    void goToScreenIsAListOfTheProjectsScreens()
    {
        loadForProperties("<mui><button id='a' goto='b'>A</button><button id='b' goto='nowhere'>B</button><button id='c'>C</button></mui>");
        auto items = [](QComboBox *c) { QStringList l; for (int k = 0; k < c->count(); ++k) l << c->itemText(k); return l; };
        m_win->m_session.select(byId("a"));
        auto *c = qobject_cast<QComboBox *>(propertyEditor("Go to screen"));
        QVERIFY(c && !c->isEditable());
        QCOMPARE(items(c), QStringList({ "(none)", "a", "b", "c" }));
        QCOMPARE(c->currentText(), QString("b"));
        m_win->m_session.select(byId("b"));
        c = qobject_cast<QComboBox *>(propertyEditor("Go to screen"));
        QCOMPARE(c->currentText(), QString("nowhere (no such screen)"));
        QCOMPARE(byId("b")->attr("goto"), QString("nowhere"));                  // shown, and not lost
        m_win->m_session.select(byId("c"));
        c = qobject_cast<QComboBox *>(propertyEditor("Go to screen"));
        c->setCurrentIndex(3);
        emit c->activated(3);
        QCOMPARE(byId("c")->attr("goto"), QString("c"));
        emit c->activated(0);
        QVERIFY(!byId("c")->has("goto"));
        auto *back = qobject_cast<QCheckBox *>(propertyEditor("Go back"));
        QVERIFY(back);
        back->setChecked(true);
        QCOMPARE(byId("c")->attr("back"), QString("true"));
    }

    // A value that the file doesn't set is dimmed, a value that the runtime limits is marked, and a container says what its children get.
    void theGridMarksDimmedLimitedAndInheritedValues()
    {
        loadForProperties("<mui><panel id='p' radius='300' w='-5' opacity='120'><button id='b'>B</button></panel></mui>");
        m_win->m_session.select(byId("p"));
        auto labelItem = [this](const QString &label) {
            QTreeWidget *tree = m_win->findChild<QTreeWidget *>("propertyTree");
            QTreeWidgetItem *found = nullptr;
            std::function<void(QTreeWidgetItem *)> walk = [&](QTreeWidgetItem *it) {
                if (it->text(0) == label) found = it;
                for (int k = 0; k < it->childCount(); ++k) walk(it->child(k));
            };
            for (int k = 0; k < tree->topLevelItemCount(); ++k) walk(tree->topLevelItem(k));
            return found;
        };
        // Dim: the border width isn't set, the opacity is.
        QVERIFY(propertyEditor("Border width")->property("unset").toBool());
        QVERIFY(!propertyEditor("Opacity")->property("unset").toBool());
        // Limited: radius 300 is 255 in the runtime, and a negative width shows nothing.
        QTreeWidgetItem *radius = labelItem("Corner radius"), *width = labelItem("Width"), *top = labelItem("Top");
        QVERIFY(radius && width && top);
        QVERIFY(radius->toolTip(0).contains("limits it to 255"));
        QVERIFY(propertyEditor("Corner radius")->property("warn").toBool());
        QVERIFY(width->toolTip(0).contains("negative"));
        QVERIFY(!top->toolTip(0).contains("limits") && !top->toolTip(0).contains("negative"));
        QVERIFY(!propertyEditor("Top")->property("warn").toBool());
        // A container says what an element inside it gets. A button, which has no children, doesn't.
        QVERIFY(labelItem("Opacity")->toolTip(0).contains("fades with it"));
        QVERIFY(labelItem("Background")->toolTip(0).contains("unless they set their own"));
        m_win->m_session.select(byId("b"));
        QVERIFY(!labelItem("Opacity")->toolTip(0).contains("fades with it"));
    }

    // The tracks of a grid are a list: add, remove, move, and edit a row. A row that isn't a size is red and the attribute keeps its
    // last good value.
    void theTracksOfAGridAreAListEditor()
    {
        loadForProperties("<mui><grid id='g' rows='28,1fr' cols='100'><label id='x' row='0' col='0'/></grid></mui>");
        m_win->m_session.select(byId("g"));
        auto *e = qobject_cast<ListEditor *>(propertyEditor("Row heights"));
        QVERIFY(e);
        QCOMPARE(e->entries(), QStringList({ "28", "1fr" }));
        e->list()->setCurrentRow(1);
        e->addButton()->click();                                          // after the selected row
        QCOMPARE(byId("g")->attr("rows"), QString("28,1fr,1fr"));
        e = qobject_cast<ListEditor *>(propertyEditor("Row heights"));
        e->list()->item(1)->setText("40");
        QCOMPARE(byId("g")->attr("rows"), QString("28,40,1fr"));
        // Not a size: the box says why, and the file keeps the last good text.
        e->list()->item(1)->setText("tall");
        QVERIFY(!e->isValid());
        QVERIFY(e->list()->item(1)->toolTip().contains("isn't a size"));
        QCOMPARE(byId("g")->attr("rows"), QString("28,40,1fr"));
        e->list()->item(1)->setText("2fr");
        QVERIFY(e->isValid());
        QCOMPARE(byId("g")->attr("rows"), QString("28,2fr,1fr"));
        // Move it up, then remove the last row.
        e->list()->setCurrentRow(1);
        e->upButton()->click();
        QCOMPARE(byId("g")->attr("rows"), QString("2fr,28,1fr"));
        e->list()->setCurrentRow(2);
        e->removeButton()->click();
        QCOMPARE(byId("g")->attr("rows"), QString("2fr,28"));
        QCOMPARE(e->downButton()->isEnabled(), false);                     // the last row can't go down
        // More than the runtime has room for is refused as a whole.
        QVERIFY(!ListEditor::checkList(ListEditor::Kind::Tracks, QStringList(17, "1")).isEmpty());
        QVERIFY(ListEditor::checkList(ListEditor::Kind::Tracks, QStringList(16, "1")).isEmpty());
        // Sizes: pixels and shares, as the runtime reads them.
        for (const char *ok : { "0", "40", "30000", "1fr", "12fr" }) QVERIFY2(ListEditor::check(ListEditor::Kind::Tracks, ok).isEmpty(), ok);
        for (const char *bad : { "", "fr", "-1", "40px", "50%", "auto", "1.5", "99999" }) QVERIFY2(!ListEditor::check(ListEditor::Kind::Tracks, bad).isEmpty(), bad);
    }

    // The buttons of a dialog are a list of names, up to six, with no comma in a name.
    void theButtonsOfADialogAreAListEditor()
    {
        loadForProperties("<mui><dialog id='d' open='true' buttons='Yes,No'/></mui>");
        m_win->m_session.select(byId("d"));
        auto *e = qobject_cast<ListEditor *>(propertyEditor("Buttons"));
        QVERIFY(e);
        QCOMPARE(e->entries(), QStringList({ "Yes", "No" }));
        e->list()->item(0)->setText("Save");
        QCOMPARE(byId("d")->attr("buttons"), QString("Save,No"));
        e->list()->item(0)->setText("A,B");                                // a comma would split the name in two
        QVERIFY(!e->isValid());
        QCOMPARE(byId("d")->attr("buttons"), QString("Save,No"));
        e->list()->item(0)->setText("Save");
        for (int k = 0; k < 4; ++k) e->addButton()->click();               // six buttons
        QCOMPARE(e->entries().size(), 6);
        QVERIFY(e->isValid());
        const QString six = byId("d")->attr("buttons");
        e = qobject_cast<ListEditor *>(propertyEditor("Buttons"));
        e->addButton()->click();                                           // a seventh doesn't fit
        QVERIFY(!e->isValid());
        QCOMPARE(byId("d")->attr("buttons"), six);
    }

    // The tabs of a tab view are a list of their titles: the rows add, remove, rename, and move the tab elements, and Undo takes each back.
    void theTabsOfATabViewAreAListEditor()
    {
        loadForProperties("<mui><tabview id='tv'><tab id='a' title='One'/><tab id='b' title='Two'/></tabview></mui>");
        m_win->m_session.select(byId("tv"));
        auto titles = [this] { QStringList l; for (Node *k : byId("tv")->children) l << k->attr("title"); return l; };
        auto *e = qobject_cast<ListEditor *>(propertyEditor("Tabs"));
        QVERIFY(e);
        QCOMPARE(e->entries(), QStringList({ "One", "Two" }));
        e->list()->item(0)->setText("First");
        QTRY_COMPARE(titles(), QStringList({ "First", "Two" }));
        e = qobject_cast<ListEditor *>(propertyEditor("Tabs"));
        e->list()->setCurrentRow(1);
        e->addButton()->click();
        QTRY_COMPARE(byId("tv")->children.size(), 3);
        QCOMPARE(byId("tv")->children.last()->attr("title"), QString("Tab 3"));
        e = qobject_cast<ListEditor *>(propertyEditor("Tabs"));
        QCOMPARE(e->entries(), QStringList({ "First", "Two", "Tab 3" }));
        e->list()->setCurrentRow(2);
        e->upButton()->click();
        QTRY_COMPARE(titles(), QStringList({ "First", "Tab 3", "Two" }));
        e = qobject_cast<ListEditor *>(propertyEditor("Tabs"));
        e->list()->setCurrentRow(0);
        e->removeButton()->click();
        QTRY_COMPARE(titles(), QStringList({ "Tab 3", "Two" }));
        m_win->m_doc->undo()->undo();
        QCOMPARE(titles(), QStringList({ "First", "Tab 3", "Two" }));
    }

    // Sizes say "px", and take a percent where the runtime takes one. Opacity is 0 to 255 and takes a percent too.
    void numberBoxesSayPxAndTakePercent()
    {
        loadForProperties("<mui><panel id='p' x='20' w='50%' radius='4' opacity='120'/></mui>");
        m_win->m_session.select(byId("p"));
        auto *radius = qobject_cast<QSpinBox *>(propertyEditor("Corner radius"));
        QVERIFY(radius);
        QVERIFY(radius->suffix().contains("px"));
        QVERIFY(radius->text().contains("4"));
        // Left is in pixels, Width is a percent: the label is there for one and not the other.
        auto *left = qobject_cast<QLineEdit *>(propertyEditor("Left"));
        auto *width = qobject_cast<QLineEdit *>(propertyEditor("Width"));
        QVERIFY(left && width);
        QLabel *lu = left->findChild<QLabel *>("unitLabel"), *wu = width->findChild<QLabel *>("unitLabel");
        QVERIFY(lu && wu);
        QVERIFY(!lu->isHidden());
        QVERIFY(wu->isHidden());
        // The text keeps clear of the label, at any size of the font: the right margin is at least as wide as the label.
        QVERIFY(left->textMargins().right() >= lu->sizeHint().width());
        QVERIFY(lu->geometry().right() <= left->width());
        // Typing a percent in an x, y, w, or h writes it as it is.
        left->setText("25%");
        emit left->textEdited("25%");
        QCOMPARE(byId("p")->attr("x"), QString("25%"));
        // Opacity: the percent is beside the number, and "50%" is 128.
        auto *opacity = qobject_cast<QSpinBox *>(propertyEditor("Opacity"));
        QVERIFY(opacity);
        QCOMPARE(opacity->text(), QString("120  (47%)"));
        opacity->findChild<QLineEdit *>()->setText("50%");
        opacity->interpretText();
        QCOMPARE(byId("p")->attr("opacity"), QString("128"));
        opacity->findChild<QLineEdit *>()->setText("200");
        opacity->interpretText();
        QCOMPARE(byId("p")->attr("opacity"), QString("200"));
    }

    // The panel offers what the runtime uses for the element. What the file holds for the rest stays, and a quiet line says so.
    void theGridLeavesOutWhatTheRuntimeDoesNotUse()
    {
        loadForProperties("<mui><label id='l' bg='#112233' radius='4' color='#ffffff' goto='b'>L</label><button id='b' bg='#112233'>B</button><row id='r' radius='3'/></mui>");
        auto labels = [this] {
            QStringList l;
            QTreeWidget *tree = m_win->findChild<QTreeWidget *>("propertyTree");
            std::function<void(QTreeWidgetItem *)> walk = [&](QTreeWidgetItem *it) { l << it->text(0); for (int k = 0; k < it->childCount(); ++k) walk(it->child(k)); };
            for (int k = 0; k < tree->topLevelItemCount(); ++k) walk(tree->topLevelItem(k));
            return l;
        };
        m_win->m_session.select(byId("l"));
        QStringList l = labels();
        QVERIFY(l.contains("Text color") && l.contains("Font"));              // a label draws its color and its font
        QVERIFY(!l.contains("Background") && !l.contains("Corner radius") && !l.contains("Border width"));
        QVERIFY(!l.contains("On change"));                                     // a label sends no event
        QVERIFY(l.contains("Go to screen") && l.contains("Go back") && l.contains("On click"));      // but it does get a click
        QStringList also = l.filter("Also set in the file");
        QCOMPARE(also.size(), 1);
        QVERIFY(also[0].contains("bg") && also[0].contains("radius") && !also[0].contains("goto") && !also[0].contains("color,"));
        QCOMPARE(byId("l")->attr("bg"), QString("#112233"));                   // nothing was taken out of the file
        QCOMPARE(byId("l")->attr("radius"), QString("4"));
        m_win->m_session.select(byId("b"));
        l = labels();
        QVERIFY(l.contains("Background") && l.contains("Corner radius") && l.contains("On click"));
        QVERIFY(l.filter("Also set in the file").isEmpty());                   // a button draws all of it
        QVERIFY(!l.contains("On change"));
        m_win->m_session.select(byId("r"));
        l = labels();
        QVERIFY(!l.contains("Corner radius") && l.filter("Also set in the file").size() == 1);
    }

    // Every text that the user reads is in the Text group, the way a container places its children is in Children, and the labels
    // say what a value is.
    void textAndChildrenHaveGroupsAndPlainNames()
    {
        loadForProperties("<mui><checkbox id='c'/><dialog id='d' open='true'/><tabview id='tv'><tab id='t'/></tabview><toggle id='g'/>"
                          "<textfield id='f'/><row id='r'><button id='b'>B</button></row><grid id='gr'><label id='x' row='0' col='0'/></grid>"
                          "<label id='l'>L</label><label id='l2'/></mui>");
        QTreeWidget *tree = m_win->findChild<QTreeWidget *>("propertyTree");
        auto group = [&](const QString &label) -> QString {
            for (int g = 0; g < tree->topLevelItemCount(); ++g)
                for (int k = 0; k < tree->topLevelItem(g)->childCount(); ++k)
                    if (tree->topLevelItem(g)->child(k)->text(0) == label) return tree->topLevelItem(g)->data(0, Qt::UserRole).toString();
            return {};
        };
        m_win->m_session.select(byId("c"));
        QCOMPARE(group("Text"), QString("Text"));
        QCOMPARE(group("Checked"), QString("Data"));
        m_win->m_session.select(byId("d"));
        QCOMPARE(group("Title"), QString("Text"));
        QCOMPARE(group("Message"), QString("Text"));
        QCOMPARE(group("Buttons"), QString("Text"));
        m_win->m_session.select(byId("t"));
        QCOMPARE(group("Title"), QString("Text"));
        m_win->m_session.select(byId("l"));
        QCOMPARE(group("Text"), QString("Text"));
        m_win->m_session.select(byId("tv"));
        QCOMPARE(group("First tab shown"), QString("Data"));
        m_win->m_session.select(byId("g"));
        QCOMPARE(group("Checked"), QString("Data"));
        m_win->m_session.select(byId("f"));
        QCOMPARE(group("Max length"), QString("Data"));
        QVERIFY(qobject_cast<QSpinBox *>(propertyEditor("Max length"))->suffix().contains("characters"));
        m_win->m_session.select(byId("r"));
        for (const char *name : { "Gap", "Padding", "Along", "Across", "Wrap lines", "Fit content" }) QCOMPARE(group(name), QString("Children"));
        QCOMPARE(group("Left"), QString("Layout"));                               // where the row is, and not how it places its children
        m_win->m_session.select(byId("gr"));
        QCOMPARE(group("Row heights"), QString("Children"));
        QCOMPARE(group("Column widths"), QString("Children"));
        // A child of a row says what the empty choice means.
        m_win->m_session.select(byId("b"));
        auto *self = qobject_cast<QComboBox *>(propertyEditor("Align self"));
        QVERIFY(self);
        QCOMPARE(self->itemText(0), QString("(from container)"));
        QCOMPARE(self->currentIndex(), 0);
        self->setCurrentIndex(2);
        emit self->activated(2);
        QCOMPARE(byId("b")->attr("self"), QString("center"));
        emit self->activated(0);
        QVERIFY(!byId("b")->has("self"));
    }

    // Two elements with one name: both rows say so, and nothing is changed in the file.
    void aNameThatAnotherElementHasIsMarked()
    {
        loadForProperties("<mui><button id='a'>A</button><button id='b'>B</button></mui>");
        m_win->m_session.select(byId("a"));
        QTreeWidget *tree = m_win->findChild<QTreeWidget *>("propertyTree");
        auto nameTip = [&] {
            for (int g = 0; g < tree->topLevelItemCount(); ++g)
                for (int k = 0; k < tree->topLevelItem(g)->childCount(); ++k)
                    if (tree->topLevelItem(g)->child(k)->text(0) == "Name") return tree->topLevelItem(g)->child(k)->toolTip(0);
            return QString();
        };
        QVERIFY(!nameTip().contains("Another element"));
        Node *second = byId("b");                 // by pointer, because the name that finds it is about to change
        Edit::setAttr(m_win->m_doc, second, "id", QString("a"), "Rename");
        m_win->m_session.select(second);
        QVERIFY(nameTip().contains("Another element has this name"));
        QVERIFY(propertyEditor("Name")->property("warn").toBool());
    }

    // The search box shows the rows whose label or attribute name has the text, and the groups that have one. It opens a group
    // that you closed, only while you search, and it keeps what you chose.
    void theSearchBoxFiltersTheRows()
    {
        loadForProperties("<mui><button id='b' border-color='#ff0000'>B</button></mui>");
        m_win->m_session.select(byId("b"));
        auto *search = m_win->findChild<QLineEdit *>("propertySearch");
        QTreeWidget *tree = m_win->findChild<QTreeWidget *>("propertyTree");
        QVERIFY(search && tree);
        auto visibleRows = [&] {
            QStringList l;
            for (int g = 0; g < tree->topLevelItemCount(); ++g)
                for (int k = 0; k < tree->topLevelItem(g)->childCount(); ++k)
                    if (!tree->topLevelItem(g)->child(k)->isHidden() && !tree->topLevelItem(g)->isHidden()) l << tree->topLevelItem(g)->child(k)->text(0);
            return l;
        };
        const QStringList all = visibleRows();
        QVERIFY(all.size() > 10);
        search->setText("color");                                  // the label "Text color", and the name border-color
        QStringList some = visibleRows();
        QVERIFY(some.contains("Text color") && some.contains("Border color") && !some.contains("Gap") && !some.contains("Left"));
        search->setText("border-c");                                 // the name in the file
        QCOMPARE(visibleRows(), QStringList({ "Border color" }));
        int shownGroups = 0;
        for (int g = 0; g < tree->topLevelItemCount(); ++g) shownGroups += !tree->topLevelItem(g)->isHidden();
        QCOMPARE(shownGroups, 1);                                    // the other groups have nothing to show
        search->setText("nothing like it");
        QVERIFY(visibleRows().isEmpty());
        // A selection of another element keeps the search.
        m_win->m_session.select(nullptr);
        m_win->m_session.select(byId("b"));
        QVERIFY(visibleRows().isEmpty());
        search->clear();
        QCOMPARE(visibleRows(), all);
    }

    // A value that the file sets has a button that takes it out. The attribute leaves the file, and the button goes.
    void aValueThatTheFileSetsCanBeReset()
    {
        loadForProperties("<mui><button id='b' radius='6' x='10'>B</button><label id='l'>L</label></mui>");
        m_win->m_session.select(byId("b"));
        QTreeWidget *tree = m_win->findChild<QTreeWidget *>("propertyTree");
        auto resetOf = [&](const QString &label) -> QToolButton * {
            QWidget *e = propertyEditor(label);
            return e && e->parentWidget() ? e->parentWidget()->findChild<QToolButton *>("propReset") : nullptr;
        };
        QToolButton *r = resetOf("Corner radius");
        QVERIFY(r);
        QVERIFY(!r->isHidden());
        QVERIFY(resetOf("Border width") && resetOf("Border width")->isHidden());          // not set: nothing to reset
        QVERIFY(!resetOf("Name"));                                                       // the name has no default
        r->click();
        QVERIFY(!byId("b")->has("radius"));
        QVERIFY(byId("b")->has("x"));                                                     // nothing else changed
        QVERIFY(resetOf("Corner radius")->isHidden());
        m_win->m_doc->undo()->undo();                                                     // one undo step
        QCOMPARE(byId("b")->attr("radius"), QString("6"));
        Q_UNUSED(tree);
    }

    // The name and the type show once for an element with no name.
    void theHeaderNamesTheElementOnce()
    {
        loadForProperties("<mui><button>B</button><label id='l'>L</label></mui>");
        auto *title = m_win->findChild<QLabel *>("propHelp");
        QVERIFY(title);
        m_win->m_session.select(m_win->m_doc->root()->children.first());
        QCOMPARE(title->text().count("button", Qt::CaseInsensitive), 1);
    }

    // The text of an element has room for lines.
    void theTextOfAnElementCanHaveLines()
    {
        loadForProperties("<mui><label id='l'>One\nTwo</label></mui>");
        m_win->m_session.select(byId("l"));
        auto *e = qobject_cast<QPlainTextEdit *>(propertyEditor("Text"));
        QVERIFY(e);
        QCOMPARE(e->toPlainText(), QString("One\nTwo"));
        QVERIFY(e->sizeHint().height() >= e->fontMetrics().lineSpacing() * 3);
        e->setPlainText("One\nTwo\nThree");
        QCOMPARE(byId("l")->text, QString("One\nTwo\nThree"));
        m_win->m_doc->undo()->undo();
        QCOMPARE(byId("l")->text, QString("One\nTwo"));
    }

    // A slider's value starts at its minimum, as the runtime's table says, and so does the panel.
    void aSliderValueDefaultsToItsMinimum()
    {
        loadForProperties("<mui><slider id='s' min='20' max='80'/><slider id='t'/></mui>");
        m_win->m_session.select(byId("s"));
        QCOMPARE(qobject_cast<QSpinBox *>(propertyEditor("Value"))->value(), 20);
        m_win->m_session.select(byId("t"));
        QCOMPARE(qobject_cast<QSpinBox *>(propertyEditor("Value"))->value(), 0);
    }

    // The projects that you opened are in File > Open Recent, newest first, ten at most.
    void recentProjectsAreRemembered()
    {
        QSettings().remove("recent/projects");
        QTemporaryDir dir;
        QStringList made;
        for (int k = 0; k < 12; ++k) {
            Project p;
            p.create(dir.filePath(QString("p%1.muiproj").arg(k)), QString("p%1").arg(k));
            QString err;
            QVERIFY2(p.save(&err), qPrintable(err));
            made << p.path();
            QVERIFY(m_win->openFile(p.path()));
        }
        QStringList recent = MainWindow::recentProjects();
        QCOMPARE(recent.size(), 10);                                       // the oldest two are off the list
        QCOMPARE(QFileInfo(recent.first()).fileName(), QString("p11.muiproj"));
        QVERIFY(!recent.contains(QDir::cleanPath(made[0])));
        // Opening one again puts it at the top, once.
        QVERIFY(m_win->openFile(made[5]));
        recent = MainWindow::recentProjects();
        QCOMPARE(QFileInfo(recent.first()).fileName(), QString("p5.muiproj"));
        QCOMPARE(recent.count(QDir::cleanPath(made[5])), 1);
        // The menu lists them, with Clear at the end.
        QMenu *menu = m_win->m_recentMenu;
        emit menu->aboutToShow();
        QCOMPARE(menu->actions().size(), 10 + 2);                          // the list, the separator, and Clear
        QVERIFY(menu->actions().last()->isEnabled());
        // A file that is gone: a message, and it is off the list.
        QFile::remove(made[11]);
        answer({ QMessageBox::Ok });
        QVERIFY(!m_win->openRecent(QDir::cleanPath(made[11])));
        QVERIFY(!MainWindow::recentProjects().contains(QDir::cleanPath(made[11])));
        QCOMPARE(m_asked, 1);
        // Screens that an older version listed are left out.
        QSettings().setValue("recent/projects", QStringList({ dir.filePath("old.screen"), made[3] }));
        QCOMPARE(MainWindow::recentProjects(), QStringList({ made[3] }));
        // A new window starts with an untitled project, whatever the list holds.
        {
            MainWindow fresh;
            QVERIFY(fresh.isUntitled());
            QCOMPARE(fresh.m_tabs->count(), 1);
            QCOMPARE(fresh.m_tabs->tabData(0).toString(), QString("main"));
            QCOMPARE(fresh.m_project.screens, QStringList({ "main" }));
        }
        m_win->clearRecent();
        QVERIFY(MainWindow::recentProjects().isEmpty());
        emit menu->aboutToShow();
        QVERIFY(!menu->actions().last()->isEnabled());
    }

    // A path that ends in .muiproj opens as a project from every way in (the Open dialog, the command line, a drop).
    void openingAProjectFileOpensTheProject()
    {
        QTemporaryDir dir;
        {
            QFile f(dir.filePath("s.screen"));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(kScreen);
        }
        Project p;
        p.create(dir.filePath("other.muiproj"), "other");
        p.screens = { "s.screen" };
        QString err;
        QVERIFY2(p.inlineScreenFiles(&err), qPrintable(err));
        QVERIFY2(p.save(&err), qPrintable(err));
        QVERIFY(m_win->openFile(dir.filePath("other.muiproj")));
        QCOMPARE(m_win->m_project.name(), QString("other"));
        QCOMPARE(m_win->m_project.screens, QStringList({ "s" }));
    }

    // A progress bar without a value draws 0 in the runtime, so the grid shows 0 and not another number.
    void aRowIsOneStepInFromItsGroupHeader()
    {
        loadForProperties("<mui><button id='b' x='5'>B</button></mui>");
        m_win->m_session.select(byId("b"));
        auto *tree = m_win->findChild<QTreeWidget *>("propertyTree");
        QVERIFY(tree && tree->topLevelItemCount() > 1);
        QTreeWidgetItem *header = tree->topLevelItem(0);
        QVERIFY(header->childCount() > 0);
        // The step is in logical pixels, so the screen's scale factor widens it: 12 at 100% is 24 device pixels at 200%.
        const int step = tree->visualRect(tree->indexFromItem(header->child(0), 0)).left() - tree->visualRect(tree->indexFromItem(header, 0)).left();
        QVERIFY2(step >= 12, qPrintable(QString::number(step)));
        const qreal ratio = tree->devicePixelRatioF();
        QVERIFY(step * ratio >= 12 * ratio);
        // Bold labels are the ones that the file sets, and the tooltip says it. A label that isn't bold has no such line.
        QTreeWidgetItem *set = nullptr, *unset = nullptr;
        for (int g = 0; g < tree->topLevelItemCount(); ++g)
            for (int k = 0; k < tree->topLevelItem(g)->childCount(); ++k) {
                QTreeWidgetItem *it = tree->topLevelItem(g)->child(k);
                if (it->text(0) == "Left") set = it;
                if (it->text(0) == "Top") unset = it;
            }
        QVERIFY(set && unset);
        QVERIFY(set->toolTip(0).contains("Set in the file"));
        QVERIFY(!unset->toolTip(0).contains("Set in the file"));
        QVERIFY(unset->toolTip(0).contains("Top"));                 // the hint is still there
    }

    void fontAndImageAreFixedListsWithNone()
    {
        Resource f;
        f.name = "ui_font";
        f.kind = Resource::Kind::Font;
        Resource img;
        img.name = "logo";
        m_win->m_project.resources = { f, img };
        loadForProperties("<mui><label id='a'>A</label><label id='b' font='ui_font'/><label id='c' font='gone'/><image id='i' src='logo'/></mui>");
        auto items = [](QComboBox *c) { QStringList l; for (int k = 0; k < c->count(); ++k) l << c->itemText(k); return l; };
        m_win->m_session.select(byId("a"));
        auto *font = qobject_cast<QComboBox *>(propertyEditor("Font"));
        QVERIFY(font && !font->isEditable());                                    // a list, and not a text box
        QCOMPARE(items(font), QStringList({ "(default font)", "ui_font" }));        // the project's fonts only
        QCOMPARE(font->currentIndex(), 0);
        m_win->m_session.select(byId("b"));
        QCOMPARE(qobject_cast<QComboBox *>(propertyEditor("Font"))->currentText(), QString("ui_font"));
        m_win->m_session.select(byId("c"));                                       // a name the project hasn't: shown, marked, kept
        font = qobject_cast<QComboBox *>(propertyEditor("Font"));
        QCOMPARE(font->currentText(), QString("gone (not in the project)"));
        QCOMPARE(byId("c")->attr("font"), QString("gone"));
        // Picking from the list writes the name, and (none) takes the attribute away.
        font->setCurrentIndex(1);
        emit font->activated(1);
        QCOMPARE(byId("c")->attr("font"), QString("ui_font"));
        emit font->activated(0);
        QVERIFY(!byId("c")->has("font"));
        m_win->m_session.select(byId("i"));
        auto *src = qobject_cast<QComboBox *>(propertyEditor("Source"));
        QVERIFY(src && !src->isEditable());
        QCOMPARE(items(src), QStringList({ "(none)", "logo" }));
        QCOMPARE(src->currentText(), QString("logo"));
        m_win->m_project.resources.clear();
    }

    void anEventHandlerOffersTheFunctionsOfTheScript()
    {
        loadForProperties("<mui><button id='b' onclick='on_go'>B</button><script type='muis'><![CDATA[\nvoid on_go() {}\nvoid on_other() {}\n]]></script></mui>");
        m_win->m_session.select(byId("b"));
        auto *c = qobject_cast<QComboBox *>(propertyEditor("On click"));
        QVERIFY(c && c->isEditable());                                            // you can still type a name that isn't written yet
        QStringList l;
        for (int k = 0; k < c->count(); ++k) l << c->itemText(k);
        QCOMPARE(l, QStringList({ "(none)", "on_go", "on_other" }));
        QCOMPARE(c->currentText(), QString("on_go"));
        c->setCurrentIndex(2);
        emit c->activated(2);
        QCOMPARE(byId("b")->attr("onclick"), QString("on_other"));
        emit c->activated(0);
        QVERIFY(!byId("b")->has("onclick"));
    }

    void aProgressBarWithoutAValueShowsZero()
    {
        loadForProperties("<mui><progress id='p'/><progress id='q' value='70'/></mui>");
        m_win->m_session.select(byId("p"));
        auto *spin = qobject_cast<QSpinBox *>(propertyEditor("Value"));
        QVERIFY(spin);
        QCOMPARE(spin->value(), 0);
        m_win->m_session.select(byId("q"));
        QCOMPARE(qobject_cast<QSpinBox *>(propertyEditor("Value"))->value(), 70);
    }

    // Text that isn't a color stays in the box with an error state. It doesn't change the element, and it isn't
    // thrown away when the focus leaves. Fixing it writes the color.
    void aColorThatIsntOneStaysAndShowsAnError()
    {
        loadForProperties("<mui><panel id='p' bg='#112233'/></mui>");
        m_win->m_session.select(byId("p"));
        QWidget *host = propertyEditor("Background");
        QVERIFY(host);
        auto *edit = host->findChild<QLineEdit *>();
        QVERIFY(edit);
        QCOMPARE(edit->text(), QString("#112233"));
        edit->selectAll();
        QTest::keyClicks(edit, "notacolor");
        QVERIFY(edit->property("invalid").toBool());
        QVERIFY(!edit->toolTip().isEmpty());
        QCOMPARE(byId("p")->attr("bg"), QString("#112233"));          // the last good color stays
        m_win->m_session.select(nullptr);
        m_win->m_session.select(byId("p"));                         // a new grid for the same element
        edit = propertyEditor("Background")->findChild<QLineEdit *>();
        edit->selectAll();
        QTest::keyClicks(edit, "notacolor");
        Edit::setAttr(m_win->m_doc, byId("p"), "x", QString("5"), "Move");   // a refresh while the text is wrong
        QApplication::processEvents();
        QCOMPARE(edit->text(), QString("notacolor"));
        edit->selectAll();
        QTest::keyClicks(edit, "red");
        QVERIFY(!edit->property("invalid").toBool());
        QCOMPARE(byId("p")->attr("bg"), QString("red"));
    }

    // The header item of a property group, by its name.
    static QTreeWidgetItem *groupHeader(QTreeWidget *tree, const QString &name)
    {
        for (int k = 0; k < tree->topLevelItemCount(); ++k)
            if (tree->topLevelItem(k)->data(0, Qt::UserRole).toString() == name) return tree->topLevelItem(k);
        return nullptr;
    }

    // A click on a group's header opens or closes it. The state is for the group's name, so it holds for the next element
    // of the same kind, without a rebuild (which would reset the scroll position and the focus), and for a new grid, such
    // as the one after a restart. A closed group shows how many of its values are set.
    void aGroupCollapsesAndStaysCollapsed()
    {
        QSettings().remove("properties/collapsedGroups");
        loadForProperties("<mui><button id='a' bg='red'>x</button><button id='b'>y</button></mui>");
        m_win->m_session.select(byId("a"));
        QTreeWidget *tree = m_win->findChild<QTreeWidget *>("propertyTree");
        QTreeWidgetItem *head = groupHeader(tree, "Appearance");
        QVERIFY(head);
        QVERIFY(head->isExpanded());
        QVERIFY(!head->text(0).contains("("));
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, tree->visualItemRect(head).center());
        QVERIFY(!head->isExpanded());
        QVERIFY2(head->text(0).contains("(1)"), qPrintable(head->text(0)));     // the background of "a" is set

        m_win->m_session.select(byId("b"));
        QCOMPARE(groupHeader(tree, "Appearance"), head);                           // the same item: no rebuild
        QVERIFY(!head->isExpanded());
        QVERIFY(!head->text(0).contains("("));                                     // "b" sets nothing there
        QVERIFY(groupHeader(tree, "Layout")->isExpanded());                        // the other groups are as they were

        PropertyGrid later(&m_win->m_session);                                     // what a restart builds
        QVERIFY(!groupHeader(later.findChild<QTreeWidget *>("propertyTree"), "Appearance")->isExpanded());
        QVERIFY(groupHeader(later.findChild<QTreeWidget *>("propertyTree"), "Layout")->isExpanded());

        // The keyboard: Space and Enter toggle, Right opens, Left closes.
        tree->setCurrentItem(head);
        QTest::keyClick(tree, Qt::Key_Space);
        QVERIFY(head->isExpanded());
        QTest::keyClick(tree, Qt::Key_Return);
        QVERIFY(!head->isExpanded());
        QTest::keyClick(tree, Qt::Key_Right);
        QVERIFY(head->isExpanded());
        QTest::keyClick(tree, Qt::Key_Left);
        QVERIFY(!head->isExpanded());

        // A different kind of element has other rows, and the group is still closed.
        loadForProperties("<mui><slider id='s'/></mui>");
        m_win->m_session.select(byId("s"));
        QVERIFY(!groupHeader(tree, "Appearance")->isExpanded());

        head = groupHeader(tree, "Appearance");
        head->setExpanded(true);                                                   // leave the setting as it was
        QVERIFY(QSettings().value("properties/collapsedGroups").toStringList().isEmpty());
    }

    // The tags that the panel tests loop over, with one element of each.
    static QByteArray everyKind()
    {
        return "<mui><panel id='pan'/><label id='lab'>x</label><button id='btn'>x</button><checkbox id='chk'/><toggle id='tgl'/>"
               "<slider id='sld'/><progress id='prg'/><textfield id='txt'/><image id='img'/><separator id='sep'/>"
               "<tabview id='tabs'><tab id='t1'/></tabview><row id='rw'><button id='rb'>x</button></row><column id='col'/>"
               "<grid id='grd' rows='20' cols='1fr'><label id='gl'/></grid><keyboard id='kbd'/><dialog id='dlg' open='true'/></mui>";
    }

    // Every row has a hint on its label and on its editor, so it says what a value is wherever you point.
    void everyPropertyHasAHintOnItsEditor()
    {
        loadForProperties(everyKind());
        QTreeWidget *tree = m_win->findChild<QTreeWidget *>("propertyTree");
        QStringList bare;
        int rows = 0;
        for (const char *id : { "pan", "lab", "btn", "chk", "tgl", "sld", "prg", "txt", "img", "sep", "tabs", "t1", "rw", "rb", "col", "grd", "gl", "kbd", "dlg" }) {
            m_win->m_session.select(byId(id));
            std::function<void(QTreeWidgetItem *)> walk = [&](QTreeWidgetItem *item) {
                if (QWidget *cell = tree->itemWidget(item, 1)) {
                    ++rows;
                    if (cell->layout()->itemAt(0)->widget()->toolTip().isEmpty() || item->toolTip(0).isEmpty()) bare << QString("%1: %2").arg(id, item->text(0));
                }
                for (int k = 0; k < item->childCount(); ++k) walk(item->child(k));
            };
            for (int k = 0; k < tree->topLevelItemCount(); ++k) walk(tree->topLevelItem(k));
        }
        QVERIFY(rows > 100);
        QVERIFY2(bare.isEmpty(), qPrintable(bare.mid(0, 5).join(", ")));
    }

    // Tab goes down the rows in the order that they are shown, for each kind of element.
    void tabGoesDownThePropertiesInOrder()
    {
        loadForProperties(everyKind());
        QTreeWidget *tree = m_win->findChild<QTreeWidget *>("propertyTree");
        auto focusable = [](QWidget *w) {
            if (qobject_cast<QComboBox *>(w->parentWidget())) return false;       // the combo box's own line edit
            if (w->objectName() == "propReset") return false;                       // the mouse resets a value, and Tab skips the button
            return qobject_cast<QLineEdit *>(w) || qobject_cast<QSpinBox *>(w) || qobject_cast<QComboBox *>(w) || qobject_cast<QCheckBox *>(w) ||
                   qobject_cast<QToolButton *>(w);
        };
        for (const char *id : { "btn", "sld", "dlg", "gl", "rb", "txt" }) {
            m_win->m_session.select(byId(id));
            QList<QWidget *> shown;                                                // in row order
            std::function<void(QTreeWidgetItem *)> walk = [&](QTreeWidgetItem *item) {
                if (QWidget *cell = tree->itemWidget(item, 1))
                    for (QWidget *w : cell->findChildren<QWidget *>())
                        if (focusable(w)) shown << w;
                for (int k = 0; k < item->childCount(); ++k) walk(item->child(k));
            };
            for (int k = 0; k < tree->topLevelItemCount(); ++k) walk(tree->topLevelItem(k));
            QList<QWidget *> visited;                                              // in the focus chain, after the tree
            for (QWidget *w = tree->nextInFocusChain(); w && w != tree; w = w->nextInFocusChain())
                if (shown.contains(w)) visited << w;
            QVERIFY2(shown.size() > 10, id);
            QCOMPARE(visited, shown);
        }
    }

    // A combo box and a spin box show an arrow, in both themes, and the pictures that the style sheet names exist.
    void theThemeDrawsArrowsOnComboBoxesAndSpinBoxes()
    {
        const Theme::Mode before = Theme::load();
        for (Theme::Mode mode : { Theme::Mode::Dark, Theme::Mode::Light }) {
            Theme::apply(*qApp, mode);
            const QString css = qApp->styleSheet();
            for (const char *rule : { "QComboBox::down-arrow", "QSpinBox::up-arrow", "QSpinBox::down-arrow", "QSpinBox::up-button", "QCheckBox:focus" })
                QVERIFY2(css.contains(rule), rule);
            QVERIFY(!css.contains("QSpinBox::up-button { width: 0"));
            QRegularExpressionMatchIterator it = QRegularExpression("url\\((:[^)]+)\\)").globalMatch(css);
            int urls = 0;
            while (it.hasNext()) {
                const QString path = it.next().captured(1);
                ++urls;
                QVERIFY2(QFile::exists(path), qPrintable(path));
            }
            QVERIFY(urls >= 4);
            QVERIFY2(!css.contains("%mode%"), "a style sheet token wasn't replaced");
        }
        Theme::apply(*qApp, before);
    }

    // A wheel turn over an editor that has no focus scrolls the panel, and doesn't change a number by accident.
    void aWheelOverAnUnfocusedEditorDoesNotChangeIt()
    {
        loadForProperties("<mui><slider id='s' min='0' max='100' value='30'/></mui>");
        m_win->m_session.select(byId("s"));
        auto *spin = qobject_cast<QSpinBox *>(propertyEditor("Value"));
        QVERIFY(spin);
        QVERIFY(!spin->hasFocus());
        QCOMPARE(spin->value(), 30);
        QWheelEvent wheel(QPointF(5, 5), spin->mapToGlobal(QPointF(5, 5)), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(spin, &wheel);
        QCOMPARE(spin->value(), 30);
        QCOMPARE(byId("s")->attr("value"), QString("30"));
    }

    // An editor in the property grid is never shorter than its own minimum height, so no text, border, or
    // drop-down is cut off. The check is for every kind of element, at the normal font and at a large one, which is
    // what a high-DPI screen or a bigger system font gives to the rows.
    void thePropertyEditorsAreNeverClipped()
    {
        const QByteArray xml =
            "<mui><style>.a { bg: red }</style><panel id='pan'/><label id='lab'>x</label><button id='btn'>x</button>"
            "<checkbox id='chk'/><toggle id='tgl'/><slider id='sld'/><progress id='prg'/><textfield id='txt'/>"
            "<image id='img'/><separator id='sep'/><tabview id='tabs'><tab id='t1'/></tabview>"
            "<row id='rw'><button id='rb'>x</button></row><column id='col'/><grid id='grd' rows='20' cols='1fr'><label id='gl'/></grid>"
            "<keyboard id='kbd'/><dialog id='dlg' open='true'/></mui>";
        XmlResult parsed = XmlIO::parse(xml);
        QVERIFY(parsed.ok());
        m_win->m_doc->reset(parsed.root.release(), m_win->m_doc->device());
        QTreeWidget *tree = m_win->findChild<QTreeWidget *>("propertyTree");
        QVERIFY(tree);
        const QFont normal = QApplication::font();
        QStringList clipped;
        int rows = 0;
        for (const double scale : { 1.0, 2.0 }) {
            QFont f = normal;
            f.setPointSizeF(normal.pointSizeF() * scale);
            QApplication::setFont(f);
            for (const char *id : { "pan", "lab", "btn", "chk", "tgl", "sld", "prg", "txt", "img", "sep", "tabs", "t1", "rw", "rb", "col", "grd", "gl", "kbd", "dlg" }) {
                m_win->m_session.select(nullptr);
                m_win->m_session.select(byId(id));
                tree->doItemsLayout();
                QApplication::processEvents();
                std::function<void(QTreeWidgetItem *)> walk = [&](QTreeWidgetItem *item) {
                    if (QWidget *cell = tree->itemWidget(item, 1)) {
                        QWidget *top = cell->layout()->itemAt(0)->widget();
                        const auto edits = top->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly);
                        QList<QWidget *> parts = edits;
                        parts.prepend(top);
                        for (QWidget *w : std::as_const(parts)) {
                            if (!qobject_cast<QLineEdit *>(w) && !qobject_cast<QSpinBox *>(w) && !qobject_cast<QComboBox *>(w)) continue;
                            if (qobject_cast<QComboBox *>(w->parentWidget())) continue;       // the combo box sizes its own line edit
                            ++rows;
                            // A unit at the end of a box has its own room, so the text doesn't run under it, at every size of the font.
                            if (auto *edit = qobject_cast<QLineEdit *>(w))
                                if (QLabel *unit = edit->findChild<QLabel *>("unitLabel"))
                                    if (edit->textMargins().right() < unit->sizeHint().width())
                                        clipped << QString("%1 x%2: %3 has text under its unit").arg(id).arg(scale).arg(item->text(0));
                            // The room that the row gives the editor. The cell has its place from the tree even when the row is off screen, but the editor in it has no layout yet.
                            const QMargins m = cell->layout()->contentsMargins();
                            const int room = cell->height() - m.top() - m.bottom();
                            if (room < w->minimumSizeHint().height())
                                clipped << QString("%1 x%2: %3 is %4 tall and needs %5 (hint %6, cell %7, item %8)").arg(id).arg(scale).arg(item->text(0)).arg(room).arg(w->minimumSizeHint().height()).arg(w->sizeHint().height()).arg(cell->height()).arg(tree->visualItemRect(item).height());
                        }
                    }
                    for (int k = 0; k < item->childCount(); ++k) walk(item->child(k));
                };
                for (int k = 0; k < tree->topLevelItemCount(); ++k) walk(tree->topLevelItem(k));
            }
        }
        QApplication::setFont(normal);
        QVERIFY2(rows > 100, "the check looked at too few editors");
        QVERIFY2(clipped.isEmpty(), qPrintable(clipped.mid(0, 6).join("\n") + QString("\n(%1 clipped of %2)").arg(clipped.size()).arg(rows)));
    }

    // ---- the title bars
    // Run these with QT_QPA_PLATFORM=windows to check what Windows is told about the frame. Offscreen, only the
    // widgets are checked.

    void theTitleBarHoldsTheMenusAndSaysWhatIsWhere()
    {
#ifndef Q_OS_WIN
        QSKIP("Studio draws its own title bar on Windows only.");
#endif
        auto *bar = qobject_cast<chrome::TitleBar *>(m_win->menuWidget());
        QVERIFY(bar);
        QCOMPARE(bar->menus(), m_win->menus());
        QCOMPARE(m_win->menus()->actions().size(), 7);
        QVERIFY(QTest::qWaitForWindowExposed(m_win.get()));
        const QPoint file = m_win->menus()->mapTo(bar, m_win->menus()->actionGeometry(m_win->menus()->actions().first()).center());
        QCOMPARE(bar->partAt(file), chrome::TitleBar::Part::Control);
        QCOMPARE(bar->partAt(QPoint(18, bar->height() / 2)), chrome::TitleBar::Part::Icon);
        const QPoint empty(bar->maximizeButton()->x() - 60, bar->height() / 2);
        QCOMPARE(bar->partAt(empty), chrome::TitleBar::Part::Empty);
        QCOMPARE(bar->partAt(bar->maximizeButton()->geometry().center()), chrome::TitleBar::Part::Control);
#ifdef Q_OS_WIN
        if (QGuiApplication::platformName() != "windows") return;
        const HWND handle = reinterpret_cast<HWND>(m_win->winId());
        RECT outer, inner;
        GetWindowRect(handle, &outer);
        GetClientRect(handle, &inner);
        QCOMPARE(inner.right, outer.right - outer.left);        // no frame of Windows's own
        QCOMPARE(inner.bottom, outer.bottom - outer.top);
        const LONG style = GetWindowLongW(handle, GWL_STYLE);
        QVERIFY((style & WS_THICKFRAME) && (style & WS_MAXIMIZEBOX) && (style & WS_MINIMIZEBOX) && (style & WS_SYSMENU));
        const double dpr = m_win->devicePixelRatioF();
        auto hit = [&](const QPoint &inWindow) {
            POINT p{ LONG(inWindow.x() * dpr), LONG(inWindow.y() * dpr) };
            ClientToScreen(handle, &p);
            return int(SendMessageW(handle, WM_NCHITTEST, 0, MAKELPARAM(p.x, p.y)));
        };
        QCOMPARE(hit(bar->mapTo(m_win.get(), empty)), HTCAPTION);
        QCOMPARE(hit(bar->mapTo(m_win.get(), file)), HTCLIENT);
        QCOMPARE(hit(bar->mapTo(m_win.get(), QPoint(18, bar->height() / 2))), HTSYSMENU);
        QCOMPARE(hit(bar->maximizeButton()->mapTo(m_win.get(), bar->maximizeButton()->rect().center())), HTMAXBUTTON);  // snap layouts
        QCOMPARE(hit(QPoint(1, 1)), HTTOPLEFT);
        QCOMPARE(hit(QPoint(m_win->width() - 2, m_win->height() / 2)), HTRIGHT);
        QCOMPARE(hit(QPoint(m_win->width() / 2, m_win->height() - 2)), HTBOTTOM);

        // The maximize button, as Windows reports a click on it. A maximized window ends at the taskbar.
        const QRect before = m_win->geometry();
        SendMessageW(handle, WM_NCLBUTTONDOWN, HTMAXBUTTON, 0);
        SendMessageW(handle, WM_NCLBUTTONUP, HTMAXBUTTON, 0);
        QTRY_VERIFY(IsZoomed(handle));
        MONITORINFO screen{};
        screen.cbSize = sizeof screen;
        QVERIFY(GetMonitorInfoW(MonitorFromWindow(handle, MONITOR_DEFAULTTONEAREST), &screen));
        GetClientRect(handle, &inner);
        POINT corner{ 0, 0 };
        ClientToScreen(handle, &corner);
        QCOMPARE(corner.x, screen.rcWork.left);
        QCOMPARE(corner.y, screen.rcWork.top);
        QCOMPARE(inner.right, screen.rcWork.right - screen.rcWork.left);
        m_win->setMaximized(false);
        QTRY_VERIFY(!IsZoomed(handle));
        QTRY_COMPARE(m_win->geometry(), before);
#endif
    }

    void altAndALetterOpensItsMenu()
    {
        QVERIFY(QTest::qWaitForWindowExposed(m_win.get()));
        m_win->activateWindow();
        QTest::keyClick(m_win.get(), Qt::Key_F, Qt::AltModifier);
        QTRY_VERIFY(qobject_cast<QMenu *>(QApplication::activePopupWidget()));
        QApplication::activePopupWidget()->close();
    }

    void everyDialogGetsTheTitleBar()
    {
#ifndef Q_OS_WIN
        QSKIP("Studio draws its own title bar on Windows only.");
#endif
        m_poll.stop();                  // it cancels a message box as soon as it opens
        chrome::useOwnTitleBars();
        QMessageBox box(QMessageBox::Question, "Title", "Text", QMessageBox::Ok, m_win.get());
        QDialog plain(m_win.get());
        plain.setWindowTitle("Plain");
        new QVBoxLayout(&plain);
        plain.resize(300, 200);
        for (QDialog *d : { static_cast<QDialog *>(&box), &plain }) {
            d->show();
            QVERIFY(d->isVisible());             // a widget of ours, not a dialog of Windows
            auto *bar = d->findChild<chrome::TitleBar *>(QString(), Qt::FindDirectChildrenOnly);
            QVERIFY(bar);
            QVERIFY(!bar->menus() && !bar->maximizeButton());
#ifdef Q_OS_WIN
            if (QGuiApplication::platformName() == "windows") {
                const HWND handle = reinterpret_cast<HWND>(d->winId());
                RECT outer, inner;
                GetWindowRect(handle, &outer);
                GetClientRect(handle, &inner);
                QCOMPARE(inner.bottom, outer.bottom - outer.top);
                QVERIFY(QTest::qWaitForWindowExposed(d));
                const int beside = bar->findChild<chrome::CaptionButton *>()->x() - 6;      // left of the close button
                POINT p{ LONG(beside * d->devicePixelRatioF()), LONG(17 * d->devicePixelRatioF()) };
                ClientToScreen(handle, &p);
                QCOMPARE(int(SendMessageW(handle, WM_NCHITTEST, 0, MAKELPARAM(p.x, p.y))), HTCAPTION);
            }
#endif
            d->close();
        }
        m_poll.start(5);
    }

    void theToolboxOffersEveryElement()
    {
        Toolbox box;
        QStringList shown;
        for (QTreeWidgetItemIterator it(&box); *it; ++it) shown << (*it)->text(0);
        for (const TagDef &tag : Schema::tags())
            if (!tag.group.isEmpty()) QVERIFY2(shown.contains(tag.title), qPrintable(tag.title));
    }

    // ---- board events

    // The whole way of a template, as a user goes it: a new project, a template designed on the canvas, a screen with a
    // button whose script adds a copy, a test of the click, the bundle, and the C code. tests/e2e then compiles and runs
    // what this leaves in E2E_DIR.
    void aTemplateWorksFromNewProjectToTheDevice()
    {
        QDir(QStringLiteral(E2E_DIR)).removeRecursively();
        QVERIFY(QDir().mkpath(QStringLiteral(E2E_DIR)));
        m_win->newProject();
        QVERIFY(m_win->saveProjectTo(QStringLiteral(E2E_DIR "/app.muiproj")));

        auto drop = [&](const char *tag, int x, int y) -> Node * {
            DesignCanvas *c = m_win->m_canvas;
            QCoreApplication::processEvents();
            c->renderNow();
            for (int wy = 0; wy < c->height(); ++wy)
                for (int wx = 0; wx < c->width(); ++wx) {
                    if (c->toDevice(QPoint(wx, wy)) != QPoint(x, y)) continue;
                    QMimeData mime;
                    mime.setData("application/x-mui-tag", tag);
                    QDropEvent ev(QPointF(wx, wy), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
                    c->dropEvent(&ev);
                    c->renderNow();
                    return m_win->m_session.selected();
                }
            return nullptr;
        };
        auto type = [&](const char *property, const QString &value) {
            auto *edit = qobject_cast<QLineEdit *>(propertyEditor(property));
            QVERIFY2(edit, property);
            edit->setFocus();
            edit->selectAll();
            QTest::keyClicks(edit, value);
            QTest::keyClick(edit, Qt::Key_Return);
            QCoreApplication::processEvents();
        };
        auto pick = [&](const char *property, const QString &value) {
            auto *combo = qobject_cast<QComboBox *>(propertyEditor(property));
            QVERIFY2(combo, property);
            const int at = combo->findText(value);
            QVERIFY2(at >= 0, qPrintable(value + " is not offered"));
            combo->setCurrentIndex(at);
            emit combo->activated(at);
            QCoreApplication::processEvents();
        };
        ScriptPanel *panel = m_win->m_scriptPanel;
        auto script = [&](const QString &text) {
            QCoreApplication::processEvents();
            if (!panel->script()) panel->findChild<QPushButton *>("addScript")->click();
            QVERIFY(panel->script());
            panel->editor()->setPlainText(text);
            panel->checkNow();
            QVERIFY2(panel->editor()->problems().isEmpty(), qPrintable(panel->editor()->problems().value(0).message));
        };

        // The template: a panel with a label and a button that removes the copy.
        m_inputs = { "Row" };
        emit m_win->m_explorer->addTemplate();
        QCOMPARE(m_win->m_doc->path(), Project::templateKey("Row"));
        Node *title = drop("label", 8, 8);
        QVERIFY2(title && title->tag == "label" && title->parent->tag == "panel", qPrintable((title ? title->tag + " in " + title->parent->tag : QString("nothing")) + ": " + XmlIO::write(m_win->m_doc->root(), m_win->m_doc->device())));
        type("Name", "title");
        QCOMPARE(title->attr("id"), QString("title"));
        Node *del = drop("button", 120, 8);
        QVERIFY(del && del->tag == "button" && del->parent->tag == "panel");
        script("void drop_row() {\n    Row.remove();\n}\n");
        m_win->m_session.select(del);
        pick("On click", "drop_row");
        QCOMPARE(del->attr("onclick"), QString("drop_row"));

        // The screen: a list and a button.
        m_win->openScreen("main");
        QVERIFY(!m_win->m_doc->path().startsWith('#'));
        Node *list = drop("panel", 10, 10);
        QVERIFY(list && list->tag == "panel");
        type("Name", "list");
        Node *go = drop("button", 10, 190);
        QVERIFY(go && go->tag == "button");
        type("Name", "go");
        script("void add_row() {\n    Row *r = template(\"Row\", list);\n    r.title.text = \"hot\";\n}\n");
        m_win->m_session.select(go);
        pick("On click", "add_row");
        // The two scripts are tabs in the strip: one of the template and one of the screen.
        QStringList scriptTabs;
        for (const QString &text : tabTexts()) if (text.startsWith("{ } ")) scriptTabs << text;
        QVERIFY2(scriptTabs.size() == 2, qPrintable(tabTexts().join("|")));
        QVERIFY2(scriptTabs.join("|").contains("Row") && scriptTabs.join("|").contains("main"), qPrintable(scriptTabs.join("|")));
        m_win->aSave->trigger();
        QVERIFY(!m_win->m_doc->isModified());

        // Test the click: the copy appears with its parts, and its button removes it.
        bool tested = false;
        m_onTest = [&](EventTestDialog *dialog) {
            auto *events = dialog->findChild<QComboBox *>("testEvent");
            auto *raise = dialog->findChild<QPushButton *>("testRaise");
            const int at = events->findText("click: go");
            QVERIFY2(at >= 0, qPrintable(dialog->findChild<QLabel *>("testProblem")->text()));
            events->setCurrentIndex(at);
            QVERIFY(raise->isEnabled());
            raise->click();
            QCOMPARE(dialog->findChild<QLabel *>("testProblem")->text(), QString());
            const Node *shown = nullptr;
            for (const Node *n : dialog->tester()->screen().root()->children)
                if (n->attr("id") == "list") shown = n;
            QVERIFY(shown && shown->children.size() == 1);
            const Node *row = shown->children.at(0);
            QCOMPARE(row->attr("id"), QString("#1"));
            QCOMPARE(row->children.at(0)->attr("id"), QString("#1.title"));
            QCOMPARE(row->children.at(0)->attr("text"), QString("hot"));
            int remove = -1;
            for (int i = 0; i < events->count(); ++i)
                if (events->itemText(i).contains("#1")) remove = i;
            QVERIFY2(remove >= 0, "the button of the copy isn't offered");
            events->setCurrentIndex(remove);
            raise->click();
            QCOMPARE(dialog->findChild<QLabel *>("testProblem")->text(), QString());
            QCOMPARE(shown->children.size(), 0);
            tested = true;
        };
        m_win->aTestEvents->trigger();
        QVERIFY(tested);

        m_win->aBundle->trigger();
        QVERIFY2(QFile::exists(QStringLiteral(E2E_DIR "/build/bundle/c/ui_bundle_data.c")), "no bundle");
        m_win->aExportC->trigger();
        QVERIFY2(QFile::exists(QStringLiteral(E2E_DIR "/build/c/ui.c")), "no exported code");
        for (Document *d : m_win->m_docs) d->markSaved();
    }

    void aBoardEventAddsCopiesOfATemplate()
    {
        QTemporaryDir dir;
        Project p;
        p.create(dir.filePath("t.muiproj"), "t");
        p.screens = QStringList{ "a.screen" };
        p.resources.clear();
        p.edit("board", [](Project &q) { q.boardFile = "board.muis"; });
        auto write = [&](const char *name, const QByteArray &text) {
            QFile f(dir.filePath(name));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(text);
        };
        write("board.muis", "event void reading(int value);\n");
        write("a.screen", "<mui><panel id=\"list\"/><script type=\"muis\">void reading(int value) { Row *r = template(\"Row\", list); r.title.text = \"hot\"; }</script></mui>");
        QVERIFY(p.inlineScreenFiles(nullptr));
        const QString row = Project::templateKey("Row");
        p.edit("template", [&](Project &q) {
            q.templates << row;
            q.screenText.insert(row, "<mui><panel><label id=\"title\">-</label></panel></mui>");
        });
        EventTester t;
        QString error;
        QVERIFY2(t.load(p, "a", &error), qPrintable(error));
        QVERIFY2(t.fire("reading", { "1" }, &error), qPrintable(error));
        const Node *list = t.screen().root()->children.at(0);
        QCOMPARE(list->children.size(), 1);
        QCOMPARE(list->children.at(0)->attr("id"), QString("#1"));
        QCOMPARE(list->children.at(0)->children.at(0)->attr("text"), QString("hot"));
    }

    void aBoardEventRunsTheScreensScripts()
    {
        QTemporaryDir dir;
        Project p;
        p.create(dir.filePath("e.muiproj"), "e");
        p.screens = QStringList{ "a.screen" };
        p.resources.clear();
        p.edit("board", [](Project &q) { q.boardFile = "board.muis"; });
        auto write = [&](const char *name, const QByteArray &text) {
            QFile f(dir.filePath(name));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(text);
        };
        write("board.muis", "board void report(int v, const char s[]);\nevent void reading(int value, const char who[]);\nevent void many(const int v[]);\n");
        write("a.screen", "<mui><label id=\"out\">-</label><slider id=\"level\" min=\"0\" max=\"100\"/>"
                       "<script type=\"muis\">int total; bind level->value = total;\n"
                       "void reading(int value, const char who[]) { total += value; out->text = \"hot\"; report(total, who); navigate(\"a\"); }\n"
                       "void many(const int v[]) { print(len(v) + v[1]); v[9]; }</script></mui>");

        QVERIFY(p.inlineScreenFiles(nullptr));
        EventTester t;
        QString error;
        QVERIFY2(t.load(p, "a", &error), qPrintable(error));
        QCOMPARE(t.events().size(), 2);
        QVERIFY2(t.fire("reading", { "30", "tank" }, &error), qPrintable(error));
        QVERIFY2(t.fire("reading", { "12", "tank" }, &error), qPrintable(error));
        QCOMPARE(t.log().filter("board_report").last(), QString("board_report(42, \"tank\")"));
        QVERIFY(t.log().join('\n').contains("show the screen a"));
        QCOMPARE(t.screen().root()->children.at(0)->attr("text"), QString("hot"));
        QCOMPARE(t.screen().root()->children.at(1)->attr("value"), QString("42"));        // by the bind
        QVERIFY(!t.fire("reading", { "x", "tank" }, &error));
        QVERIFY2(error.contains("value"), qPrintable(error));
        QVERIFY(!t.fire("many", { "5, 6, 7" }, &error));                                  // v[9] is outside
        QVERIFY2(error.contains("line"), qPrintable(error));
        QVERIFY(t.log().contains("print: 9"));

        // The dialog raises what you type, and shows what happened.
        EventTestDialog dialog(p, "a");
        auto *edits = dialog.findChild<QComboBox *>("testEvent");
        QCOMPARE(edits->count(), 2);
        const QList<QLineEdit *> fields = dialog.findChildren<QLineEdit *>();
        QCOMPARE(fields.size(), 2);
        fields[0]->setText("7");
        fields[1]->setText("pump");
        dialog.findChild<QPushButton *>("testRaise")->click();
        QVERIFY(dialog.findChild<QPlainTextEdit *>("testLog")->toPlainText().contains("board_report(7, \"pump\")"));
    }

    // ---- the icon

    void theIconLoadsAtEverySize()
    {
        const QString full = ":/icon/mui-studio.svg", simple = ":/icon/mui-studio-small.svg";
        QImage previous;
        for (int s : AppIcon::sizes()) {
            const QImage img = AppIcon::render(full, simple, s);
            QCOMPARE(img.size(), QSize(s, s));
            if (!AppIcon::usesSimpleDrawing(s)) {
                QCOMPARE(qAlpha(img.pixel(0, 0)), 0);                   // a margin outside the tile
                QCOMPARE(qAlpha(img.pixel(s / 2, s / 2)), 255);
            } else {
                // The small mark has no tile: "m" over "UI", with a row between them that stays clear of the face.
                int solid = 0;
                for (int y = 0; y < s; ++y)
                    for (int x = 0; x < s; ++x) solid += qAlpha(img.pixel(x, y)) == 255;
                QVERIFY2(solid > s * s / 3 && solid < s * s * 3 / 4, qPrintable(QString("size %1: %2 pixels").arg(s).arg(solid)));
                for (int x = 0; x < s; ++x) {
                    const QRgb c = img.pixel(x, s == 16 ? 7 : s == 20 ? 9 : s == 24 ? 11 : 14);
                    QVERIFY(qAlpha(c) == 0 || qRed(c) > qBlue(c));      // at most the magenta side of the "m"
                }
            }
            // The magenta ring is on show, even at 16 pixels.
            int accent = 0;
            for (int y = 0; y < s; ++y)
                for (int x = 0; x < s; ++x) {
                    const QRgb c = img.pixel(x, y);
                    if (qRed(c) > 140 && qRed(c) > qGreen(c) + 50 && qRed(c) > qBlue(c) + 50) ++accent;
                }
            QVERIFY2(accent >= qMax(3, s * s / 100), qPrintable(QString("size %1: %2 accent pixels").arg(s).arg(accent)));
            QVERIFY(!QIcon(QPixmap::fromImage(img)).isNull());
            previous = img;
        }
        // The 16 pixel drawing is its own file, so that size isn't the large one shrunk.
        QVERIFY(AppIcon::render(simple, simple, 16) != AppIcon::render(full, full, 16));
        // The window icon has each size.
        const QList<QSize> got = AppIcon::icon().availableSizes();
        QCOMPARE(got.size(), AppIcon::sizes().size());
    }

    void theIconReadsOnTheLightAndTheDarkTheme()
    {
        for (Theme::Mode mode : { Theme::Mode::Light, Theme::Mode::Dark }) {
            ThemeManager::instance().setMode(mode, false);
            const QColor ground = Theme::colors().window;
            for (int s : { 16, 24, 32, 48 }) {
                const QImage img = AppIcon::render(":/icon/mui-studio.svg", ":/icon/mui-studio-small.svg", s);
                int differs = 0, drawn = 0;
                for (int y = 0; y < s; ++y)
                    for (int x = 0; x < s; ++x) {
                        const QRgb c = img.pixel(x, y);
                        if (qAlpha(c) < 200) continue;
                        ++drawn;
                        const int d = qMax(qAbs(qRed(c) - ground.red()), qMax(qAbs(qGreen(c) - ground.green()), qAbs(qBlue(c) - ground.blue())));
                        if (d > 50) ++differs;
                    }
                // The cream tile is close to a light window, so there the letters have to carry the icon. On a dark
                // window the tile does. The small mark is letters only, and all of it has to show.
                const int need = AppIcon::usesSimpleDrawing(s) ? drawn * 9 / 10 : mode == Theme::Mode::Light ? drawn / 5 : drawn * 9 / 10;
                QVERIFY2(differs >= need, qPrintable(QString("%1 theme, size %2: %3 of %4 pixels stand out")
                                                         .arg(mode == Theme::Mode::Light ? "light" : "dark").arg(s).arg(differs).arg(drawn)));
            }
        }
    }

    void theProgramFileGetsAnIconWithEverySize()
    {
#ifdef STUDIO_ICO_FILE
        QFile f(STUDIO_ICO_FILE);
        QVERIFY2(f.open(QIODevice::ReadOnly), "the build didn't make the .ico");
        const QByteArray b = f.readAll();
        QVERIFY(b.size() > 6);
        auto u16 = [&](int at) { return quint16(quint8(b[at]) | (quint8(b[at + 1]) << 8)); };
        QCOMPARE(int(u16(2)), 1);                                       // an icon
        QCOMPARE(int(u16(4)), int(AppIcon::sizes().size()));
        for (int i = 0; i < AppIcon::sizes().size(); ++i) {
            const int s = AppIcon::sizes()[i];
            QCOMPARE(int(quint8(b[6 + 16 * i])), s >= 256 ? 0 : s);     // 0 stands for 256
            const int size = int(u16(6 + 16 * i + 8)) | (int(u16(6 + 16 * i + 10)) << 16), at = int(u16(6 + 16 * i + 12)) | (int(u16(6 + 16 * i + 14)) << 16);
            QImage png;
            QVERIFY(png.loadFromData(b.mid(at, size), "PNG"));
            QCOMPARE(png.width(), s);
            // The frame is what the window gets.
            QCOMPARE(png, AppIcon::render(":/icon/mui-studio.svg", ":/icon/mui-studio-small.svg", s).convertToFormat(png.format()));
        }
#else
        QSKIP("The .ico is only made on Windows.");
#endif
    }

    // The shortcuts table in docs/GUIDE.md. If a key changes, this test says so, and the guide needs the same change.
    void theGuideListsTheShortcutsOfTheWindow()
    {
        const QList<QPair<QAction *, QString>> keys = {
            { m_win->aSwitchScript, "F4" }, { m_win->aNew, "Ctrl+N" }, { m_win->aOpen, "Ctrl+O" }, { m_win->aSave, "Ctrl+S" }, { m_win->aSaveAs, "Ctrl+Shift+S" },
            
            { m_win->aUndo, "Ctrl+Z" }, { m_win->aRedo, "Ctrl+Y" },
            { m_win->aCut, "Ctrl+X" }, { m_win->aCopy, "Ctrl+C" }, { m_win->aPaste, "Ctrl+V" }, { m_win->aDuplicate, "Ctrl+D" },
            { m_win->aDelete, "Del" }, { m_win->aFront, "Ctrl+Shift+]" }, { m_win->aBack, "Ctrl+Shift+[" },
            { m_win->aZoomIn, "Ctrl+=" }, { m_win->aZoomOut, "Ctrl+-" }, { m_win->aZoom100, "Ctrl+0" }, { m_win->aFit, "Ctrl+Shift+0" },
            { m_win->aPalette, "Ctrl+Shift+P" }, { m_win->aBuild, "F7" }, { m_win->aExportC, "F8" },
        };
        for (const auto &k : keys)
            QCOMPARE(k.first->shortcut().toString(QKeySequence::PortableText), k.second);
    }

    void hoverHelp()
    {
        ScriptEdit edit;
        edit.resize(500, 200);
        edit.show();
        edit.setPlainText("int n;\nprint(n);");
        const QTextCursor c(edit.document()->findBlockByNumber(1));
        const QRect r = edit.cursorRect(c);
        QHelpEvent tip(QEvent::ToolTip, r.center() + QPoint(5, 0), edit.mapToGlobal(r.center()));
        // The event must be handled without a crash, and the help text must exist for the word.
        QVERIFY(QCoreApplication::sendEvent(&edit, &tip));
        QVERIFY(!ScriptIntel::helpAt(edit.toPlainText(), 8, edit.assist()->scope()).isEmpty());
    }

    void findReplaceAndGoToLine()
    {
        ScriptEdit edit;
        ScriptFindBar bar(&edit);
        edit.resize(500, 300);
        edit.show();
        edit.setPlainText("var a = 1\nvar B = a + a\nprint A");

        // Ctrl+F opens the bar, and typing finds the first match.
        QTest::keyClick(&edit, Qt::Key_F, Qt::ControlModifier);
        QVERIFY(bar.isVisible());
        bar.findField()->setText("a");
        QCOMPARE(edit.textCursor().selectedText(), QString("a"));
        QCOMPARE(bar.matchCount(), 6);                       // a, a, B has none, `var` has one, A
        bar.findNext();
        const int first = edit.textCursor().position();
        bar.findNext();
        QVERIFY(edit.textCursor().position() > first);
        // It wraps at the end, and goes backward.
        for (int i = 0; i < 10; ++i) bar.findNext();
        QVERIFY(edit.textCursor().hasSelection());
        bar.findNext(true);
        QVERIFY(edit.textCursor().hasSelection());

        // Replace all is one undo step in the editor's document.
        bar.findField()->setText("a");
        bar.replaceField()->setText("x");
        const int n = bar.replaceAll();
        QCOMPARE(n, 6);
        QCOMPARE(edit.toPlainText(), QString("vxr x = 1\nvxr B = x + x\nprint x"));

        // Go to line, from Ctrl+G.
        QTest::keyClick(&edit, Qt::Key_G, Qt::ControlModifier);
        QVERIFY(bar.lineField()->isVisible());
        bar.lineField()->setValue(2);
        QTest::keyClick(bar.lineField(), Qt::Key_Return);
        QCOMPARE(edit.textCursor().blockNumber(), 1);
    }

    void findAndReplaceUndoWithTheDocument()
    {
        select("a");
        ScriptPanel *panel = m_win->m_scriptPanel;
        if (!panel->script()) panel->findChild<QPushButton *>("addScript")->click();
        ScriptEdit *edit = panel->editor();
        edit->setPlainText("var cat = 1\nvar cat2 = cat");
        Node *script = panel->script();
        QCOMPARE(script->text, QString("var cat = 1\nvar cat2 = cat"));
        ScriptFindBar *bar = panel->findBar();
        bar->open(ScriptFindBar::Mode::Replace);
        QVERIFY(!bar->isHidden());
        bar->findField()->setText("cat");
        bar->replaceField()->setText("dog");
        QCOMPARE(bar->replaceAll(), 3);
        QCOMPARE(script->text, QString("var dog = 1\nvar dog2 = dog"));
        m_win->m_doc->undo()->undo();
        QVERIFY(!script->text.contains("dog"));            // edits close together merge into one step
        QCOMPARE(edit->toPlainText(), script->text.isEmpty() ? ScriptStarter::screen() : script->text);       // an empty script shows the sections
        // Esc closes the bar.
        QTest::keyClick(bar->findField(), Qt::Key_Escape);
        QVERIFY(bar->isHidden());
    }

    // Saves a picture of the editor with a problem and the list open, for a person to look at.
    // It runs only when STUDIO_SHOT names a file.
    void pictureOfTheEditor()
    {
        const QString path = qEnvironmentVariable("STUDIO_SHOT");
        if (path.isEmpty()) QSKIP("set STUDIO_SHOT to a file name to save the picture");
        ThemeManager::instance().setMode(Theme::Mode::Dark, false);
        ScriptEdit edit;
        edit.resize(640, 330);
        ScriptIntel::Scope scope;
        scope.elements = { { "bar", "progress" }, { "ok", "button" }, { "ask", "dialog" } };
        edit.setScope(scope);
        edit.setIds({ "bar", "ok", "ask" });
        edit.show();
        edit.setPlainText("int count = 0;\n\n// Keep the bar in step with the slider.\nvoid level_changed(slider *who) {\n    bar->value = who->value;\n    ok->text = \"Level\";\n}\n\nvoid f() {\n    bar.");
        QTextCursor c = edit.textCursor();
        c.movePosition(QTextCursor::End);
        edit.setTextCursor(c);
        edit.assist()->showCompletion(true);
        QVERIFY(edit.assist()->listVisible());
        QTest::qWait(100);
        QVERIFY(edit.grab().save(path));
    }

    void undoActsOnTheHistoryThatChangedLast()
    {
        select("a");
        Document *doc = m_win->m_doc;
        Project &project = m_win->m_project;
        const int docSteps = doc->undo()->count();
        const QString screenName = project.screens.value(0);

        project.edit("Add screen", [](Project &p) { p.screens << "zzz.screen"; });
        QVERIFY(project.screens.contains("zzz.screen"));
        QVERIFY2(m_win->aUndo->text().contains("Add screen"), qPrintable(m_win->aUndo->text()));
        m_win->aUndo->trigger();
        QVERIFY(!project.screens.contains("zzz.screen"));
        QCOMPARE(doc->undo()->count(), docSteps);                 // the screen's history wasn't touched
        m_win->aRedo->trigger();
        QVERIFY(project.screens.contains("zzz.screen"));

        // An edit to the screen makes Undo act on the screen again.
        Node *added = Edit::add(doc, doc->root(), "label", QPoint(5, 5));
        QVERIFY(added);
        QVERIFY2(m_win->aUndo->text().contains(doc->undo()->undoText()), qPrintable(m_win->aUndo->text()));
        m_win->aUndo->trigger();
        QVERIFY(!doc->find(added->uid));
        QVERIFY(project.screens.contains("zzz.screen"));              // and the project's edit is still there
        project.edit("Remove screen", [](Project &p) { p.screens.removeAll("zzz.screen"); });
        Q_UNUSED(screenName);
    }

    void statusBarCallsAReducedDisplayAPreview()
    {
        QLabel *label = m_win->m_deviceLabel;
        m_win->m_doc->setDevice({ 320, 240, "argb8888" });
        m_win->updateStatus();
        QVERIFY(!label->text().contains("preview"));
        m_win->m_doc->setDevice({ 320, 240, "rgb565" });
        m_win->updateStatus();
        QVERIFY2(label->text().contains("preview"), qPrintable(label->text()));
        QVERIFY(!label->toolTip().isEmpty());
        m_win->m_doc->setDevice({ 320, 240, "mono1" });
        m_win->updateStatus();
        QVERIFY(label->text().contains("preview"));
    }

    void editorGoesToALine()
    {
        ScriptEdit edit;
        edit.setPlainText("one\ntwo\nthree");
        edit.goToLine(2);
        QCOMPARE(edit.textCursor().selectedText(), QString("two"));
        edit.goToLine(99);
        QCOMPARE(edit.textCursor().selectedText(), QString("three"));
    }

    void editorFollowsTheTheme()
    {
        ScriptEdit edit;
        ThemeManager::instance().setMode(Theme::Mode::Dark, false);
        const QString dark = edit.styleSheet();
        ThemeManager::instance().setMode(Theme::Mode::Light, false);
        QVERIFY(edit.styleSheet() != dark);
        QVERIFY(edit.styleSheet().contains(ThemeManager::instance().colors().editor.name()));
    }

    // The panel sends each edit to the document's undo stack.
    void scriptEditsUndoWithTheDocument()
    {
        select("a");
        Document *doc = m_win->m_doc;
        ScriptPanel *panel = m_win->m_scriptPanel;
        QVERIFY(!panel->script());                          // a.screen has no script
        auto *add = panel->findChild<QPushButton *>("addScript");
        QVERIFY(add);
        add->click();
        Node *script = panel->script();
        QVERIFY(script && script->tag == "script");
        QCOMPARE(m_win->m_session.selected(), script);

        panel->editor()->setPlainText(QString());
        QTest::keyClicks(panel->editor(), "var n = 1");
        QCOMPARE(script->text, QString("var n = 1"));
        QVERIFY(doc->isModified());

        // Undo takes the text back, in the document and in the editor.
        const int steps = doc->undo()->count();
        doc->undo()->undo();                                 // the typing
        QVERIFY(script->text != QString("var n = 1"));
        QCOMPARE(panel->editor()->toPlainText(), script->text.isEmpty() ? ScriptStarter::screen() : script->text);
        doc->undo()->redo();
        QCOMPARE(script->text, QString("var n = 1"));
        QCOMPARE(panel->editor()->toPlainText(), QString("var n = 1"));
        QCOMPARE(doc->undo()->count(), steps);

        // Selecting another element keeps the script on show. Another screen has its own.
        m_win->m_session.select(doc->root()->children[0]);
        QCOMPARE(panel->script(), script);
        select("b");
        QVERIFY(!panel->script());
        select("a");
        QCOMPARE(panel->editor()->toPlainText(), QString("var n = 1"));
    }

    // The Project Explorer follows the `assets` folder, and Save As takes it along.
    void theAssetsFolderShowsAndMovesWithTheProject()
    {
        auto row = [&](const QString &start) {
            for (QTreeWidgetItemIterator it(m_win->m_explorer); *it; ++it)
                if ((*it)->text(0).startsWith(start)) return (*it)->text(0);
            return QString();
        };
        QVERIFY(row("new.png").isEmpty());
        QVERIFY(QDir(m_dir->path()).mkpath("assets"));
        {
            QFile f(path("assets/new.png"));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("png");
        }
        QTRY_VERIFY(row("new.png").contains("not set up"));
        QVERIFY(!m_win->m_project.isModified());

        QTemporaryDir outside;
        {
            QFile f(outside.filePath("new.png"));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("another png");
        }
        Resource r;
        r.name = "pic";
        r.memory = m_win->m_project.memories.first().name;
        r.source = outside.filePath("new.png");
        QVERIFY(m_win->storeResource(r, QString()));
        QCOMPARE(m_win->m_project.resource("pic")->source, QString("assets/new_2.png"));
        QVERIFY(row("new_2.png").isEmpty());
        QVERIFY(row("new.png").contains("not set up"));
        QVERIFY(QFile::remove(path("assets/new_2.png")));
        QTRY_VERIFY(row("pic").contains("file missing"));
        QVERIFY(QFile::copy(outside.filePath("new.png"), path("assets/new_2.png")));
        QTRY_VERIFY(!row("pic").contains("file missing"));

        QTemporaryDir to;
        QVERIFY(m_win->saveProjectTo(to.filePath("copy.muiproj")));
        QVERIFY(QFile::exists(to.filePath("assets/new.png")));
        QVERIFY(QFile::exists(to.filePath("assets/new_2.png")));
        QCOMPARE(m_win->m_project.resource("pic")->source, QString("assets/new_2.png"));
        m_win->m_explorer->unwatch();
    }

    // ---- close the window

    void closeWithTwoDirtyScreens()
    {
        select("a");
        Edit::add(m_win->m_doc, m_win->m_doc->root(), "label", QPoint(5, 5));
        select("b");
        Edit::add(m_win->m_doc, m_win->m_doc->root(), "label", QPoint(5, 5));

        // One question for the project. Cancel keeps the window open, and keeps both edits.
        answer({ QMessageBox::Cancel });
        QVERIFY(!m_win->close());
        QVERIFY(m_win->isVisible());
        QCOMPARE(m_asked, 1);
        QVERIFY(m_win->m_docs["a"]->isModified());
        QVERIFY(m_win->m_docs["b"]->isModified());
        QCOMPARE(onDisk("a"), 1);

        // Save writes both.
        answer({ QMessageBox::Save });
        QVERIFY(m_win->close());
        QCOMPARE(m_unexpected, 0);
        QCOMPARE(onDisk("a"), 2);
        QCOMPARE(onDisk("b"), 2);
    }

    void closeWithTwoDirtyScreensDiscarding()
    {
        select("a");
        Edit::add(m_win->m_doc, m_win->m_doc->root(), "label", QPoint(5, 5));
        select("b");
        Edit::add(m_win->m_doc, m_win->m_doc->root(), "label", QPoint(5, 5));
        answer({ QMessageBox::Discard });
        QVERIFY(m_win->close());
        QCOMPARE(m_asked, 1);
        QCOMPARE(onDisk("a"), 1);
        QCOMPARE(onDisk("b"), 1);
    }

private:
    QString path(const QString &name) const { return m_dir->filePath(name); }

    void select(const QString &key)
    {
        m_win->m_tabs->setCurrentIndex(m_win->tabFor(key));
        QCOMPARE(m_win->m_screen, key);
        QCOMPARE(m_win->m_doc, m_win->m_docs.value(key));
    }

    // How many elements a screen has in the project file.
    int onDisk(const QString &name) const
    {
        Project p;
        QString err;
        if (!p.load(m_dir->filePath("demo.muiproj"), &err) || !p.screens.contains(name)) return -1;
        const XmlResult r = XmlIO::parse(p.screenText.value(name));
        return r.ok() ? elements(r.root.get()) : -2;
    }

    // Answers the next questions, in order. A question with no answer is cancelled and counted.
    void answer(const QList<QMessageBox::StandardButton> &buttons) { m_answers = buttons; }

    void pollDialogs()
    {
        if (auto *input = qobject_cast<QInputDialog *>(QApplication::activeModalWidget())) {
            if (m_inputs.isEmpty()) input->reject();
            else {
                input->setTextValue(m_inputs.takeFirst());
                input->accept();
            }
            return;
        }
        if (auto *test = qobject_cast<EventTestDialog *>(QApplication::activeModalWidget())) {
            if (m_onTest) std::exchange(m_onTest, nullptr)(test);
            test->reject();
            return;
        }
        auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!box) return;
        ++m_asked;
        QMessageBox::StandardButton b = QMessageBox::Cancel;
        if (m_answers.isEmpty()) ++m_unexpected;
        else b = m_answers.takeFirst();
        if (QAbstractButton *btn = box->button(b)) btn->click();
        else box->reject();
    }

    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<MainWindow> m_win;
    QTimer m_poll;
    QList<QMessageBox::StandardButton> m_answers;
    QStringList m_inputs;                                   // what to type in the next input dialogs
    std::function<void(EventTestDialog *)> m_onTest;        // what to do in the next event test
    int m_asked = 0, m_unexpected = 0;
};

QTEST_MAIN(WindowTest)
#include "test_window.moc"
