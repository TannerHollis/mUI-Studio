// SPDX-License-Identifier: GPL-3.0-only
#include "ui/EventTestDialog.h"
#include "ui/MainWindow.h"

#include <functional>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QFileDialog>
#include <QFormLayout>
#include <QInputDialog>
#include <QRegularExpression>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QDir>
#include <QDirIterator>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QPushButton>
#include <QTimer>
#include <QComboBox>
#include <QSettings>
#include <QScrollArea>
#include <QSpinBox>
#include <QStatusBar>
#include <QToolBar>
#include <QVBoxLayout>

#include "core/Arrange.h"
#include "core/Commands.h"
#include "core/Schema.h"
#include "core/XmlIO.h"
#include "render/Quantizer.h"
#include "core/Exporter.h"
#include "core/Embedded.h"
#include <QFontDatabase>
#include <QLibraryInfo>
#include <QPlainTextEdit>
#include <QSplitter>
#include "core/BundleBuilder.h"
#include "core/StaticExporter.h"
#include "ui/BuildPanel.h"
#include "ui/DesignCanvas.h"
#include "ui/ProjectDialogs.h"
#include "ui/ProjectExplorer.h"
#include "core/ScriptStarter.h"
#include "core/TargetProfile.h"
#include "ui/ScriptPanel.h"
#include "ui/SharedScriptPage.h"
#include <QStackedWidget>
#include "ui/ScriptEdit.h"
#include "ui/StylePanel.h"
#include "ui/Outline.h"
#include "ui/PropertyGrid.h"
#include "ui/AppIcon.h"
#include "ui/Theme.h"
#include "ui/ThemeManager.h"
#include "ui/Toolbox.h"

namespace {

// A project file. Projects from before the rename to mUI end in `.mguiproj`, and Studio still opens them.
bool isProjectPath(const QString &path)
{
    return path.endsWith(QStringLiteral(".muiproj"), Qt::CaseInsensitive) || path.endsWith(QStringLiteral(".mguiproj"), Qt::CaseInsensitive);
}
const int kZoomLevels[] = { 1, 2, 3, 4, 6, 8 };

void collectIds(const Node *n, QSet<QString> &ids)
{
    if (const Attr *a = n->find("id")) ids.insert(a->value);
    for (const Node *c : n->children) collectIds(c, ids);
}

void uniquify(Node *n, QSet<QString> &ids)
{
    if (n->isElement()) {
        if (const Attr *a = n->find("id")) {
            QString base = a->value;
            while (!base.isEmpty() && base.back().isDigit()) base.chop(1);
            if (base.isEmpty()) base = n->tag;
            QString id = a->value;
            for (int i = 1; ids.contains(id); ++i) id = base + QString::number(i);
            ids.insert(id);
            for (Attr &at : n->attrs)
                if (at.name == "id") at.value = id;
        }
    }
    for (Node *c : n->children) uniquify(c, ids);
}
}  // namespace

MainWindow::MainWindow() : m_session(nullptr, &m_project)
{
    resize(1280, 800);
    setMinimumSize(900, 560);

    // The first document, so that the widgets have one to show.
    m_doc = adopt(QString(), new Document);
    m_undoGroup.setActiveStack(m_doc->undo());
    m_session.setDocument(m_doc);
    m_canvas = new DesignCanvas(&m_session);
    m_scroll = new QScrollArea;
    m_scroll->setWidget(m_canvas);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setStyleSheet(QStringLiteral("QScrollArea { background: %1; }").arg(Theme::colors().workspace.name()));

    // The editor area: a tab strip like a code editor's, above the design surface.
    auto *strip = new QWidget;
    strip->setObjectName("tabStrip");
    auto *sl = new QHBoxLayout(strip);
    sl->setContentsMargins(0, 0, 8, 0);
    sl->setSpacing(0);
    m_tabs = new QTabBar;
    m_tabs->setObjectName("docTabs");
    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(true);
    m_tabs->setExpanding(false);
    m_tabs->setDrawBase(false);
    m_tabs->setUsesScrollButtons(true);
    m_tabs->setSelectionBehaviorOnRemove(QTabBar::SelectPreviousTab);
    m_deviceLabel = new QLabel;
    m_deviceLabel->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::colors().textDim.name()));
    sl->addWidget(m_tabs, 1);
    connect(m_tabs, &QTabBar::currentChanged, this, &MainWindow::switchTo);
    connect(m_tabs, &QTabBar::tabCloseRequested, this, &MainWindow::closeTab);
    sl->addWidget(m_deviceLabel);

    auto *center = new QWidget;
    auto *cl = new QVBoxLayout(center);
    cl->setContentsMargins(0, 0, 0, 0);
    cl->setSpacing(0);
    cl->addWidget(strip);
    m_scriptPanel = new ScriptPanel(&m_session);
    m_globalPage = new SharedScriptPage(&m_project, SharedScriptPage::Kind::Global);
    m_boardPage = new SharedScriptPage(&m_project, SharedScriptPage::Kind::Board);
    m_globalPage->setPeer(m_boardPage);
    m_boardPage->setPeer(m_globalPage);
    m_scriptPanel->setSharedText([this](bool board) { return (board ? m_boardPage : m_globalPage)->text(); });
    for (SharedScriptPage *p : { m_globalPage, m_boardPage }) connect(p, &SharedScriptPage::modifiedChanged, this, [this] { if (m_doc) updateTitle(); });
    m_center = new QStackedWidget;
    m_center->addWidget(m_scroll);
    m_center->addWidget(m_scriptPanel);
    m_center->addWidget(m_globalPage);
    m_center->addWidget(m_boardPage);
    cl->addWidget(m_center, 1);
    setCentralWidget(center);

    createActions();
    setAcceptDrops(true);
    createMenus();
    createToolBar();
    createDocks();
    createStatusBar();

    connect(&m_session, &Session::selectionChanged, this, &MainWindow::updateStatus);
    connect(&m_session, &Session::changed, this, &MainWindow::updateStatus);
    connect(m_canvas, &DesignCanvas::rendered, this, &MainWindow::updateStatus);
    connect(m_canvas, &DesignCanvas::zoomChanged, this, [this](int z) {
        QSignalBlocker b(m_zoomBox);
        const int i = m_zoomBox->findData(z);
        m_zoomBox->setCurrentIndex(i < 0 ? 0 : i);

    });
    connect(m_canvas, &DesignCanvas::notice, this, [this](const QString &text) { statusBar()->showMessage(text, 8000); });
    connect(m_canvas, &DesignCanvas::pointerMoved, this, [this](QPoint p, bool inside) {
        m_pointerLabel->setText(inside ? tr("%1, %2").arg(p.x()).arg(p.y()) : QString());
    });
    connect(m_canvas, &DesignCanvas::contextMenuWanted, this, [this](const QPoint &g) {
        QMenu m;
        m.addActions({ aCut, aCopy, aPaste });
        m.addSeparator();
        m.addActions({ aDuplicate, aDelete });
        m.addSeparator();
        m.addActions({ aForward, aBackward, aFront, aBack });
        m.addSeparator();
        m.addMenu(tr("Align"))->addActions(m_alignActions);
        m.addMenu(tr("Distribute"))->addActions(m_distributeActions);
        m.addMenu(tr("Make Same Size"))->addActions(m_sizeActions);
        m.addMenu(tr("In Parent"))->addActions(m_parentActions);
        m.addAction(aStepRepeat);
        m.addSeparator();
        m.addActions({ aGroup, aUngroup });
        m.exec(g);
    });
    connect(&m_undoGroup, &QUndoGroup::canUndoChanged, this, [this] { updateStatus(); });

    // Undo and Redo act on one history at a time: the project's, or the screen that is shown. The
    // one that changed last is the one they use, and so is the one where you click.
    m_undoGroup.addStack(m_project.undo());
    connect(m_project.undo(), &QUndoStack::indexChanged, this, [this] { m_undoGroup.setActiveStack(m_project.undo()); });
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
        if (!now || !isAncestorOf(now) || !m_explorer) return;
        if (m_explorer->isAncestorOf(now) || now == m_explorer) m_undoGroup.setActiveStack(m_project.undo());
        else if (m_doc && !qobject_cast<QMenuBar *>(now) && m_scriptPanel && !m_scriptPanel->isAncestorOf(now)) m_undoGroup.setActiveStack(m_doc->undo());
    });
    m_project.flush = [this] { collectScreens(); };
    connect(&m_project, &Project::changed, this, [this] { reconcileScreens(); syncDeviceFromProject(); updateTitle(); });
    connect(&m_project, &Project::screenRenamed, this, &MainWindow::screenRenamed);
    connect(&m_project, &Project::opened, this, [this] { syncDeviceFromProject(); });

    refreshIcons();
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, &MainWindow::refreshIcons);
    m_zoomBox->setCurrentIndex(qMax(0, m_zoomBox->findData(m_canvas->zoom())));
    createUntitled();
    showProject();                 // replaces the placeholder document

    QSettings s;
    if (s.contains("geometry")) {
        restorePlace(s.value("geometry").toByteArray());
        restoreState(s.value("state").toByteArray());
    }
    QTimer::singleShot(150, this, [this] { fit(); });
}

// ---------------------------------------------------------------------- setup

void MainWindow::createActions()
{
    auto act = [this](const QString &text, const QKeySequence &key = {}) {
        auto *a = new QAction(text, this);
        if (!key.isEmpty()) a->setShortcut(key);
        return a;
    };
    aNew = act(tr("&New Project"), QKeySequence::New);
    aOpen = act(tr("&Open Project…"), QKeySequence::Open);
    aSave = act(tr("&Save"), QKeySequence::Save);
    aSaveAs = act(tr("Save Project &As…"), QKeySequence::SaveAs);
    aExit = act(tr("E&xit"), QKeySequence(Qt::ALT | Qt::Key_F4));
    connect(aNew, &QAction::triggered, this, [this] {
        Document *before = m_doc;
        newProject();
        if (m_doc != before) projectProperties(0);          // set up the hardware first, and the Target tab says what it supports
    });
    connect(aOpen, &QAction::triggered, this, &MainWindow::open);
    connect(aSave, &QAction::triggered, this, [this] {
        save();
    });
    connect(aSaveAs, &QAction::triggered, this, [this] { saveAs(); });
    connect(aExit, &QAction::triggered, this, &QWidget::close);

    aUndo = m_undoGroup.createUndoAction(this, tr("&Undo"));
    aUndo->setShortcut(QKeySequence::Undo);
    aRedo = m_undoGroup.createRedoAction(this, tr("&Redo"));
    aRedo->setShortcut(QKeySequence::Redo);
    aCut = act(tr("Cu&t"), QKeySequence::Cut);
    aCopy = act(tr("&Copy"), QKeySequence::Copy);
    aPaste = act(tr("&Paste"), QKeySequence::Paste);
    aDuplicate = act(tr("&Duplicate"), QKeySequence(Qt::CTRL | Qt::Key_D));
    aDelete = act(tr("&Delete"), QKeySequence::Delete);
    aFront = act(tr("Bring to &Front"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_BracketRight));
    aBack = act(tr("Send to &Back"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_BracketLeft));
    aSelectAll = act(tr("Select &All"), QKeySequence::SelectAll);
    aSelectAll->setToolTip(tr("Select All (%1)\nSelect the element and every sibling that it has in its parent.").arg(aSelectAll->shortcut().toString(QKeySequence::NativeText)));
    aSelectScreen = act(tr("Select All on the &Screen"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_A));
    aSelectScreen->setToolTip(tr("Select All on the Screen (%1)\nSelect every element of the screen, inside containers too.").arg(aSelectScreen->shortcut().toString(QKeySequence::NativeText)));
    connect(aSelectAll, &QAction::triggered, this, [this] { selectAll(false); });
    connect(aSelectScreen, &QAction::triggered, this, [this] { selectAll(true); });
    connect(aCut, &QAction::triggered, this, [this] { copy(true); });
    connect(aCopy, &QAction::triggered, this, [this] { copy(false); });
    connect(aPaste, &QAction::triggered, this, &MainWindow::paste);
    connect(aDuplicate, &QAction::triggered, this, &MainWindow::duplicateSelected);
    connect(aDelete, &QAction::triggered, this, &MainWindow::deleteSelected);
    connect(aFront, &QAction::triggered, this, [this] { restack(true); });
    connect(aBack, &QAction::triggered, this, [this] { restack(false); });

    aSnap = act(tr("&Snap to Guides"), QKeySequence(Qt::CTRL | Qt::Key_Semicolon));
    aSnap->setCheckable(true);
    aSnap->setProperty("iconName", "snap");
    aSnap->setToolTip(tr("Snap to Guides (%1)\nA moved or resized element jumps to the edges and centers of its neighbors and its parent when it is near them. Hold Alt while you drag to place it freely. Hold Shift to keep to one axis.")
                          .arg(aSnap->shortcut().toString(QKeySequence::NativeText)));
    aSnap->setChecked(QSettings().value("canvas/snap", true).toBool());
    connect(aSnap, &QAction::toggled, this, [this](bool on) {
        QSettings().setValue("canvas/snap", on);
        if (m_canvas) m_canvas->setSnapEnabled(on);
    });

    aGrid = act(tr("Show &Grid"), QKeySequence(Qt::CTRL | Qt::Key_Apostrophe));
    aGrid->setCheckable(true);
    aGrid->setToolTip(tr("Show Grid (%1)\nDots every few pixels over the screen. While they show, a moved or resized element also snaps to them. They are not in the export.")
                          .arg(aGrid->shortcut().toString(QKeySequence::NativeText)));
    aGrid->setChecked(QSettings().value("canvas/grid", false).toBool());
    connect(aGrid, &QAction::toggled, this, [this](bool on) {
        QSettings().setValue("canvas/grid", on);
        if (m_canvas) m_canvas->setGridShown(on);
    });
    aRulers = act(tr("Show &Rulers and Guides"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R));
    aRulers->setCheckable(true);
    aRulers->setToolTip(tr("Show Rulers and Guides (%1)\nDrag from a ruler onto the screen to make a guide. Elements snap to guides. Drag a guide back onto the ruler to remove it. Guides are saved in the project, and are not in the export.")
                            .arg(aRulers->shortcut().toString(QKeySequence::NativeText)));
    aRulers->setChecked(QSettings().value("canvas/rulers", true).toBool());
    connect(aRulers, &QAction::toggled, this, [this](bool on) {
        QSettings().setValue("canvas/rulers", on);
        if (m_canvas) m_canvas->setRulersShown(on);
    });
    aClearGuides = act(tr("&Clear Guides"));
    connect(aClearGuides, &QAction::triggered, this, [this] { m_canvas->clearGuides(); });
    {
        auto *sizes = new QActionGroup(this);
        const int saved = QSettings().value("canvas/gridSize", 8).toInt();
        for (int s : { 4, 8, 10, 16, 32 }) {
            QAction *a = act(tr("%1 pixels").arg(s));
            a->setCheckable(true);
            a->setData(s);
            a->setChecked(s == saved);
            sizes->addAction(a);
            m_gridSizeActions << a;
            connect(a, &QAction::triggered, this, [this, s] {
                QSettings().setValue("canvas/gridSize", s);
                if (m_canvas) m_canvas->setGridSize(s);
            });
        }
        if (!sizes->checkedAction()) m_gridSizeActions[1]->setChecked(true);
    }

    aForward = act(tr("Bring For&ward"), QKeySequence(Qt::CTRL | Qt::Key_BracketRight));
    aBackward = act(tr("Send Back&ward"), QKeySequence(Qt::CTRL | Qt::Key_BracketLeft));
    aForward->setToolTip(tr("Bring Forward (%1)\nDraw the selected elements one place later among their siblings, so they cover the one in front. In a row, column, or grid, this moves them one place along.").arg(aForward->shortcut().toString(QKeySequence::NativeText)));
    aBackward->setToolTip(tr("Send Backward (%1)\nDraw the selected elements one place earlier among their siblings, so the one behind covers them. In a row, column, or grid, this moves them one place back.").arg(aBackward->shortcut().toString(QKeySequence::NativeText)));
    connect(aForward, &QAction::triggered, this, [this] { restackStep(1); });
    connect(aBackward, &QAction::triggered, this, [this] { restackStep(-1); });

    // Arrange. Every command works on absolute rectangles, so a selection that spans several parents lines up on the screen.
    using namespace Arrange;
    const auto ctrlAlt = [](int key) { return QKeySequence(Qt::CTRL | Qt::ALT | key); };
    const QString noAnchors = tr(" There are no anchors: an element keeps its x and y when the screen is another size.");
    m_alignActions = {
        makeArrange(tr("Align &Left"), "al-left", ctrlAlt(Qt::Key_L), tr("Line up the left edges. One element goes to the left edge of its parent."),
                    [](const QList<QRect> &r, const QRect &to) { return align(r, AlignMode::Left, to); }, true),
        makeArrange(tr("Align &Center"), "al-hcenter", ctrlAlt(Qt::Key_H), tr("Line up the centers from left to right. One element goes to the center of its parent."),
                    [](const QList<QRect> &r, const QRect &to) { return align(r, AlignMode::HCenter, to); }, true),
        makeArrange(tr("Align &Right"), "al-right", ctrlAlt(Qt::Key_R), tr("Line up the right edges. One element goes to the right edge of its parent.") + noAnchors,
                    [](const QList<QRect> &r, const QRect &to) { return align(r, AlignMode::Right, to); }, true),
        makeArrange(tr("Align &Top"), "al-top", ctrlAlt(Qt::Key_T), tr("Line up the top edges. One element goes to the top of its parent."),
                    [](const QList<QRect> &r, const QRect &to) { return align(r, AlignMode::Top, to); }, true),
        makeArrange(tr("Align &Middle"), "al-vcenter", ctrlAlt(Qt::Key_V), tr("Line up the centers from top to bottom. One element goes to the middle of its parent."),
                    [](const QList<QRect> &r, const QRect &to) { return align(r, AlignMode::VCenter, to); }, true),
        makeArrange(tr("Align &Bottom"), "al-bottom", ctrlAlt(Qt::Key_B), tr("Line up the bottom edges. One element goes to the bottom of its parent.") + noAnchors,
                    [](const QList<QRect> &r, const QRect &to) { return align(r, AlignMode::Bottom, to); }, true),
    };
    m_distributeActions = {
        makeArrange(tr("Distribute &Horizontally"), "dist-h", QKeySequence(Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_H),
                    tr("Make the gaps between three or more elements equal, from left to right. The two at the ends stay."),
                    [](const QList<QRect> &r, const QRect &) { return distribute(r, Axis::Horizontal); }, true),
        makeArrange(tr("Distribute &Vertically"), "dist-v", QKeySequence(Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_V),
                    tr("Make the gaps between three or more elements equal, from top to bottom. The two at the ends stay."),
                    [](const QList<QRect> &r, const QRect &) { return distribute(r, Axis::Vertical); }, true),
    };
    m_sizeActions = {
        makeArrange(tr("Same &Width"), "same-w", ctrlAlt(Qt::Key_W), tr("Give every selected element the width of the primary one, the first that you selected."),
                    [](const QList<QRect> &r, const QRect &) { return sameSize(r, SizeMode::Width, 0); }, false),
        makeArrange(tr("Same &Height"), "same-h", ctrlAlt(Qt::Key_E), tr("Give every selected element the height of the primary one, the first that you selected."),
                    [](const QList<QRect> &r, const QRect &) { return sameSize(r, SizeMode::Height, 0); }, false),
        makeArrange(tr("Same &Size"), "same-size", ctrlAlt(Qt::Key_Z), tr("Give every selected element the width and height of the primary one, the first that you selected."),
                    [](const QList<QRect> &r, const QRect &) { return sameSize(r, SizeMode::Both, 0); }, false),
    };

    // The tools that use the parent. They write numbers, and an element in a row, column, or grid is left alone because its container
    // places it.
    m_parentActions = {
        makeParent(tr("&Center in Parent"), "center-parent", ctrlAlt(Qt::Key_C), tr("Put each selected element in the middle of its parent, across and down."),
                   [](const QRect &r, const QRect &p) { return centerIn(r, p, true, true); }),
        makeParent(tr("Fill &Width"), "fill-w", ctrlAlt(Qt::Key_I), tr("Give each selected element the left edge and the width of its parent."),
                   [](const QRect &r, const QRect &p) { return fillParent(r, p, FillMode::Width); }),
        makeParent(tr("Fill &Height"), "fill-h", ctrlAlt(Qt::Key_J), tr("Give each selected element the top edge and the height of its parent."),
                   [](const QRect &r, const QRect &p) { return fillParent(r, p, FillMode::Height); }),
        makeParent(tr("&Fill Parent"), "fill", ctrlAlt(Qt::Key_F), tr("Give each selected element the rectangle of its parent."),
                   [](const QRect &r, const QRect &p) { return fillParent(r, p, FillMode::Both); }),
    };
    m_gapActions = {
        new QAction(tr("Set Gap &Between (Horizontally)…"), this),
        new QAction(tr("Set Gap Between (&Vertically)…"), this),
    };
    m_gapActions[0]->setToolTip(tr("Space three or more elements, or two, in a row with the gap that you type. The first stays, and the rest move after it."));
    m_gapActions[1]->setToolTip(tr("Space two or more elements in a column with the gap that you type. The first stays, and the rest move below it."));
    for (int i = 0; i < 2; ++i) {
        m_gapActions[i]->setEnabled(false);
        connect(m_gapActions[i], &QAction::triggered, this, [this, i] {
            bool ok = false;
            const int gap = QInputDialog::getInt(this, tr("Set Gap"), tr("Pixels between the elements:"), QSettings().value("arrange/gap", 8).toInt(), -1000, 1000, 1, &ok);
            if (ok) QSettings().setValue("arrange/gap", gap);
            if (ok) setGapOfSelection(i == 0 ? Arrange::Axis::Horizontal : Arrange::Axis::Vertical, gap);
        });
    }
    aGroup = new QAction(tr("&Group"), this);
    aGroup->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_G));
    aGroup->setToolTip(tr("Group (%1)\nPut the selected elements in a panel that draws nothing, so that they move and hide together.").arg(aGroup->shortcut().toString(QKeySequence::NativeText)));
    aGroup->setEnabled(false);
    connect(aGroup, &QAction::triggered, this, [this] { groupSelection(); });
    aUngroup = new QAction(tr("&Ungroup"), this);
    aUngroup->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_G));
    aUngroup->setToolTip(tr("Ungroup (%1)\nTake the elements out of the selected group, and remove its panel.").arg(aUngroup->shortcut().toString(QKeySequence::NativeText)));
    aUngroup->setEnabled(false);
    connect(aUngroup, &QAction::triggered, this, [this] { ungroupSelection(); });
    aStepRepeat = new QAction(tr("&Step and Repeat…"), this);
    aStepRepeat->setShortcut(ctrlAlt(Qt::Key_D));
    aStepRepeat->setToolTip(tr("Step and Repeat (%1)\nCopy the selection a number of times, each copy a step further than the one before.").arg(aStepRepeat->shortcut().toString(QKeySequence::NativeText)));
    aStepRepeat->setEnabled(false);
    connect(aStepRepeat, &QAction::triggered, this, [this] {
        QDialog *d = stepDialog();
        const bool ok = d->exec() == QDialog::Accepted;
        if (ok) {
            const int count = d->findChild<QSpinBox *>("stepCount")->value();
            m_lastStepDx = d->findChild<QSpinBox *>("stepDx")->value();
            m_lastStepDy = d->findChild<QSpinBox *>("stepDy")->value();
            QSettings s;
            s.setValue("arrange/stepCount", count);
            s.setValue("arrange/stepDx", m_lastStepDx);
            s.setValue("arrange/stepDy", m_lastStepDy);
            stepAndRepeat(count, m_lastStepDx, m_lastStepDy);
        }
        delete d;
    });

    aZoomIn = act(tr("Zoom &In"), QKeySequence(Qt::CTRL | Qt::Key_Equal));
    aZoomOut = act(tr("Zoom &Out"), QKeySequence(Qt::CTRL | Qt::Key_Minus));
    aZoom100 = act(tr("&Actual Size"), QKeySequence(Qt::CTRL | Qt::Key_0));
    aFit = act(tr("&Fit to Window"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_0));
    connect(aZoomIn, &QAction::triggered, this, [this] { zoomBy(1); });
    connect(aZoomOut, &QAction::triggered, this, [this] { zoomBy(-1); });
    connect(aZoom100, &QAction::triggered, this, [this] { m_canvas->setZoom(1); });
    connect(aFit, &QAction::triggered, this, &MainWindow::fit);

    aProjectProps = act(tr("Project &Properties…"));
    aSharedScripts = act(tr("&Global Script"));
    aBoardScript = act(tr("&Board Declarations"));
    aSwitchScript = act(tr("S&witch Between Screen and Script"), QKeySequence(Qt::Key_F4));
    aNewScreen = act(tr("Add &New Screen…"));
    aAddResource = act(tr("Add &Resource…"));
    aBuild = act(tr("&Build Resources"), QKeySequence(Qt::Key_F7));
    aBundle = act(tr("Build B&undle"), QKeySequence(Qt::SHIFT | Qt::Key_F7));
    aExportC = act(tr("Export &C Code"), QKeySequence(Qt::Key_F8));
    aTestEvents = act(tr("&Test Board Events..."));
    aTestEvents->setObjectName("testEvents");
    connect(aProjectProps, &QAction::triggered, this, [this] { projectProperties(0); });
    aTarget = act(tr("&Target…"));
    aTarget->setObjectName("aTarget");
    aTarget->setToolTip(tr("What your board supports. Studio keeps the screens and scripts inside it."));
    connect(aTarget, &QAction::triggered, this, [this] { projectProperties(3); });
    connect(aSharedScripts, &QAction::triggered, this, &MainWindow::sharedScripts);
    connect(aBoardScript, &QAction::triggered, this, [this] { openSharedTab(true); });
    connect(aSwitchScript, &QAction::triggered, this, &MainWindow::toggleScript);
    connect(aNewScreen, &QAction::triggered, this, &MainWindow::newScreen);
    connect(aAddResource, &QAction::triggered, this, &MainWindow::addResource);
    connect(aBuild, &QAction::triggered, this, &MainWindow::buildResources);
    connect(aBundle, &QAction::triggered, this, &MainWindow::buildBundle);
    connect(aExportC, &QAction::triggered, this, &MainWindow::exportCCode);

    aResetLayout = act(tr("&Reset Layout"));
    aResetLayout->setToolTip(tr("Put the panes back where they start"));
    connect(aResetLayout, &QAction::triggered, this, &MainWindow::resetLayout);
    aPalette = act(tr("Command &Palette…"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P));
    aDevice = act(tr("&Device…"));
    aAbout = act(tr("&About mUI Studio"));
    aLicenses = act(tr("&Licenses and Source Code…"));
    aExample = act(tr("Open &Example…"));
    aExample->setToolTip(tr("Save a copy of the thermostat example where you choose, and open it"));
    connect(aPalette, &QAction::triggered, this, &MainWindow::showPalette);
    connect(aDevice, &QAction::triggered, this, [this] { projectProperties(0); });
    connect(aAbout, &QAction::triggered, this, &MainWindow::showAbout);
    connect(aLicenses, &QAction::triggered, this, &MainWindow::showLicenses);
    connect(aExample, &QAction::triggered, this, &MainWindow::openExample);

    aThemeSystem = act(tr("Follow &System"));
    aThemeDark = act(tr("&Dark"));
    aThemeLight = act(tr("&Light"));
    aThemeMuiDark = act(tr("&mUI Dark"));
    aThemeMuiLight = act(tr("m&UI Light"));
    auto *group = new QActionGroup(this);
    int i = 0;
    const QList<QAction *> themes{ aThemeSystem, aThemeDark, aThemeLight, aThemeMuiDark, aThemeMuiLight };   // in the order of Theme::Mode
    for (QAction *a : themes) {
        a->setCheckable(true);
        group->addAction(a);
        const int mode = i++;
        connect(a, &QAction::triggered, this, [this, mode] { applyTheme(mode); });
    }
    const Theme::Mode m = ThemeManager::instance().mode();
    themes[int(m)]->setChecked(true);
}

void MainWindow::createMenus()
{
    QMenu *file = menus()->addMenu(tr("&File"));
    file->addActions({ aNew, aOpen, aExample });
    m_recentMenu = file->addMenu(tr("Open &Recent"));
    m_recentMenu->setObjectName("recentMenu");
    connect(m_recentMenu, &QMenu::aboutToShow, this, &MainWindow::rebuildRecentMenu);
    rebuildRecentMenu();
    file->addSeparator();
    file->addActions({ aSave, aSaveAs });
    file->addSeparator();
    file->addAction(aExit);

    QMenu *edit = menus()->addMenu(tr("&Edit"));
    edit->setObjectName("editMenu");
    edit->addActions({ aUndo, aRedo });
    edit->addSeparator();
    edit->addActions({ aCut, aCopy, aPaste, aDuplicate, aDelete });
    edit->addSeparator();
    edit->addActions({ aSelectAll, aSelectScreen });
    edit->addSeparator();
    edit->addActions({ aFront, aBack });

    QMenu *arrange = menus()->addMenu(tr("&Arrange"));
    arrange->setObjectName("arrangeMenu");
    QMenu *alignMenu = arrange->addMenu(tr("&Align"));
    alignMenu->addActions(m_alignActions);
    QMenu *distMenu = arrange->addMenu(tr("&Distribute"));
    distMenu->addActions(m_distributeActions);
    QMenu *sizeMenu = arrange->addMenu(tr("Make Same &Size"));
    sizeMenu->addActions(m_sizeActions);
    QMenu *parentMenu = arrange->addMenu(tr("In &Parent"));
    for (QMenu *m : { arrange, alignMenu, distMenu, sizeMenu, parentMenu }) m->setToolTipsVisible(true);        // a dimmed command says why
    parentMenu->addActions(m_parentActions);
    arrange->addActions(m_gapActions);
    arrange->addAction(aStepRepeat);
    arrange->addSeparator();
    arrange->addActions({ aGroup, aUngroup });
    arrange->addSeparator();
    arrange->addActions({ aForward, aBackward, aFront, aBack });

    QMenu *view = menus()->addMenu(tr("&View"));
    view->setObjectName("viewMenu");
    m_viewMenu = view;
    view->addAction(aSnap);
    view->addAction(aGrid);
    view->addAction(aRulers);
    view->addAction(aClearGuides);
    view->addMenu(tr("Grid &Size"))->addActions(m_gridSizeActions);
    view->addSeparator();
    view->addActions({ aZoomIn, aZoomOut, aZoom100, aFit });
    view->addSeparator();
    QMenu *theme = view->addMenu(tr("&Theme"));
    theme->addActions({ aThemeSystem, aThemeDark, aThemeLight, aThemeMuiDark, aThemeMuiLight });
    view->addSeparator();
    view->addAction(aPalette);
    view->addAction(aResetLayout);

    QMenu *project = menus()->addMenu(tr("&Project"));
    project->addActions({ aNewScreen, aAddResource });
    project->addSeparator();
    project->addAction(aBuild);
    project->addAction(aBundle);
    project->addAction(aTestEvents);
    connect(aTestEvents, &QAction::triggered, this, &MainWindow::testBoardEvents);
    project->addAction(aExportC);
    project->addSeparator();
    project->addAction(aSharedScripts);
    project->addAction(aBoardScript);
    project->addAction(aSwitchScript);
    project->addAction(aProjectProps);
    project->addAction(aTarget);

    QMenu *design = menus()->addMenu(tr("&Design"));
    design->addAction(aDevice);

    QMenu *help = menus()->addMenu(tr("&Help"));
    help->addAction(aLicenses);
    help->addAction(aAbout);
}

void MainWindow::createToolBar()
{
    m_toolbar = addToolBar(tr("Standard"));
    m_toolbar->setObjectName("standard");
    m_toolbar->setMovable(false);
    m_toolbar->setIconSize(QSize(16, 16));
    m_toolbar->addActions({ aNew, aOpen, aSave });
    m_toolbar->addSeparator();
    m_toolbar->addActions({ aUndo, aRedo });
    m_toolbar->addSeparator();
    m_toolbar->addActions({ aCut, aCopy, aPaste, aDelete });
    m_toolbar->addSeparator();

    m_zoomBox = new QComboBox;
    m_zoomBox->setEditable(false);
    m_zoomBox->setFixedWidth(82);
    for (int z : kZoomLevels) m_zoomBox->addItem(QString::number(z * 100) + "%", z);
    m_zoomBox->setToolTip(tr("Zoom"));
    connect(m_zoomBox, &QComboBox::activated, this, [this](int i) { m_canvas->setZoom(m_zoomBox->itemData(i).toInt()); });
    m_toolbar->addWidget(m_zoomBox);
    m_toolbar->addAction(aFit);
    m_toolbar->addSeparator();
    m_toolbar->addAction(aDevice);

    m_arrangeBar = addToolBar(tr("Arrange"));
    m_arrangeBar->setObjectName("arrange");
    m_arrangeBar->setMovable(false);
    m_arrangeBar->setIconSize(QSize(16, 16));
    m_arrangeBar->addActions(m_alignActions);
    m_arrangeBar->addSeparator();
    m_arrangeBar->addActions(m_distributeActions);
    m_arrangeBar->addSeparator();
    m_arrangeBar->addActions(m_sizeActions);
    m_arrangeBar->addSeparator();
    m_arrangeBar->addActions(m_parentActions);
    m_arrangeBar->addSeparator();
    m_arrangeBar->addAction(aSnap);
    for (QAction *a : { aNew, aOpen, aSave, aUndo, aRedo, aCut, aCopy, aPaste, aDelete, aFit, aDevice })
        a->setToolTip(a->text().remove('&').remove(u'…') +
                      (a->shortcut().isEmpty() ? QString() : QStringLiteral(" (%1)").arg(a->shortcut().toString(QKeySequence::NativeText))));
}

void MainWindow::createDocks()
{
    auto *toolboxDock = new QDockWidget(tr("Toolbox"), this);
    toolboxDock->setObjectName("toolbox");
    m_toolbox = new Toolbox;
    toolboxDock->setWidget(m_toolbox);
    addDockWidget(Qt::LeftDockWidgetArea, toolboxDock);
    connect(m_toolbox, &Toolbox::activated, this, &MainWindow::addElement);
    m_toolbox->setProject(&m_project);
    connect(&m_project, &Project::changed, m_toolbox, [this] { m_toolbox->setProject(&m_project); });

    auto *outlineDock = new QDockWidget(tr("Document Outline"), this);
    outlineDock->setObjectName("outline");
    m_outline = new Outline(&m_session);
    outlineDock->setWidget(m_outline);
    addDockWidget(Qt::RightDockWidgetArea, outlineDock);

    auto *propsDock = new QDockWidget(tr("Properties"), this);
    propsDock->setObjectName("properties");
    m_props = new PropertyGrid(&m_session);
    propsDock->setWidget(m_props);
    addDockWidget(Qt::RightDockWidgetArea, propsDock);

    auto *explorerDock = new QDockWidget(tr("Project Explorer"), this);
    explorerDock->setObjectName("explorer");
    m_explorer = new ProjectExplorer(&m_project);
    explorerDock->setWidget(m_explorer);
    addDockWidget(Qt::LeftDockWidgetArea, explorerDock);
    connect(m_explorer, &ProjectExplorer::screenActivated, this, &MainWindow::openScreen);
    m_explorer->setDocumentLookup([this](const QString &s) { return m_docs.value(s); });
    connect(&m_session, &Session::structureChanged, m_explorer, &ProjectExplorer::queueRebuild);
    connect(&m_session, &Session::attrChanged, m_explorer, [this](Node *n, const QString &) {
        if (n && n->tag == QLatin1String("script")) m_explorer->queueRebuild();
    });
    connect(m_explorer, &ProjectExplorer::rootScriptActivated, this, &MainWindow::openSharedTab);
    connect(m_explorer, &ProjectExplorer::scriptActivated, this, &MainWindow::openScript);
    connect(m_explorer, &ProjectExplorer::addScript, this, &MainWindow::addScript);
    connect(m_explorer, &ProjectExplorer::renameScript, this, &MainWindow::renameScript);
    connect(m_explorer, &ProjectExplorer::removeScript, this, &MainWindow::removeScript);
    connect(m_explorer, &ProjectExplorer::moveScript, this, &MainWindow::moveScript);
    connect(m_explorer, &ProjectExplorer::resourceActivated, this, &MainWindow::editResource);
    connect(m_explorer, &ProjectExplorer::configureAsset, this, &MainWindow::configureAsset);
    connect(m_explorer, &ProjectExplorer::addScreen, this, &MainWindow::newScreen);
    connect(m_explorer, &ProjectExplorer::addResource, this, &MainWindow::addResource);
    connect(m_explorer, &ProjectExplorer::addTemplate, this, &MainWindow::newTemplate);
    connect(m_explorer, &ProjectExplorer::properties, this, [this] { projectProperties(0); });
    connect(m_explorer, &ProjectExplorer::removeScreen, this, [this](const QString &s) {
        if (Project::isTemplate(s)) {
            m_project.edit(tr("Delete template"), [&](Project &p) { p.templates.removeAll(s); p.guides.remove(s); });
            m_undoGroup.setActiveStack(m_project.undo());
            return;
        }
        if (m_project.screens.size() <= 1) {
            statusBar()->showMessage(tr("A project has at least one screen."), 8000);
            return;
        }
        m_project.edit(tr("Remove screen"), [&](Project &p) { p.screens.removeAll(s); p.guides.remove(s); });
    });
    connect(m_explorer, &ProjectExplorer::askRenameScreen, this, [this](const QString &s) {
        bool ok = false;
        if (Project::isTemplate(s)) {
            const QString name = QInputDialog::getText(this, tr("Rename Template"), tr("Template name"), QLineEdit::Normal, Project::templateName(s), &ok).trimmed();
            if (ok) renameScreen(s, Project::templateKey(name));
            return;
        }
        const QString name = QInputDialog::getText(this, tr("Rename Screen"), tr("Screen name"), QLineEdit::Normal, s, &ok).trimmed();
        if (ok) renameScreen(s, name);
    });
    connect(m_explorer, &ProjectExplorer::duplicateScreen, this, &MainWindow::duplicateScreen);
    connect(m_explorer, &ProjectExplorer::removeResource, this, [this](const QString &n) {
        m_project.edit(tr("Remove resource"), [&](Project &p) { p.resources.removeIf([&](const Resource &r) { return r.name == n; }); });
    });

    m_buildDock = new QDockWidget(tr("Build Output"), this);
    m_buildDock->setObjectName("build");
    m_buildPanel = new BuildPanel;
    m_buildDock->setWidget(m_buildPanel);
    addDockWidget(Qt::BottomDockWidgetArea, m_buildDock);
    m_buildDock->hide();

    m_styleDock = new QDockWidget(tr("Styles"), this);
    m_styleDock->setObjectName("styles");
    m_stylePanel = new StylePanel(&m_session);
    m_styleDock->setWidget(m_stylePanel);
    addDockWidget(Qt::BottomDockWidgetArea, m_styleDock);
    tabifyDockWidget(m_buildDock, m_styleDock);
    m_styleDock->hide();
    connect(m_stylePanel, &StylePanel::showRequested, this, [this] { m_styleDock->show(); m_styleDock->raise(); });
    // A script that you select opens as a tab.
    connect(m_scriptPanel, &ScriptPanel::showRequested, this, &MainWindow::openScriptTab);
    connect(&m_session, &Session::structureChanged, this, &MainWindow::pruneScriptTabs);

    applyDefaultLayout();

    m_viewMenu->insertAction(m_viewMenu->actions().value(0), propsDock->toggleViewAction());
    m_viewMenu->insertAction(m_viewMenu->actions().value(0), outlineDock->toggleViewAction());
    m_viewMenu->insertAction(m_viewMenu->actions().value(0), m_buildDock->toggleViewAction());
    m_viewMenu->insertAction(m_viewMenu->actions().value(1), m_styleDock->toggleViewAction());
    m_viewMenu->insertAction(m_viewMenu->actions().value(0), explorerDock->toggleViewAction());
    m_viewMenu->insertAction(m_viewMenu->actions().value(0), toolboxDock->toggleViewAction());
}

// Puts every pane where it starts, with the sizes that suit a 1440 by 900 window: the right column is mostly Properties,
// and the panes at the bottom stay closed until you need them.
void MainWindow::applyDefaultLayout()
{
    struct Place { const char *name; Qt::DockWidgetArea area; bool visible; };
    const Place places[] = {
        { "toolbox", Qt::LeftDockWidgetArea, true },     { "explorer", Qt::LeftDockWidgetArea, true },
        { "outline", Qt::RightDockWidgetArea, true },    { "properties", Qt::RightDockWidgetArea, true },
        { "build", Qt::BottomDockWidgetArea, false },
        { "styles", Qt::BottomDockWidgetArea, false },
    };
    for (const Place &p : places) {
        QDockWidget *d = findChild<QDockWidget *>(QLatin1String(p.name));
        if (!d) continue;
        d->setFloating(false);
        removeDockWidget(d);
        addDockWidget(p.area, d);
        d->setVisible(p.visible);
    }
    tabifyDockWidget(m_buildDock, m_styleDock);
    m_buildDock->raise();
    auto *toolbox = findChild<QDockWidget *>("toolbox"), *explorer = findChild<QDockWidget *>("explorer");
    auto *outline = findChild<QDockWidget *>("outline"), *props = findChild<QDockWidget *>("properties");
    resizeDocks({ toolbox, outline }, { 210, 300 }, Qt::Horizontal);
    resizeDocks({ outline, props }, { 170, 610 }, Qt::Vertical);        // Properties shows about 18 rows
    resizeDocks({ toolbox, explorer }, { 440, 220 }, Qt::Vertical);
    resizeDocks({ m_buildDock }, { 200 }, Qt::Vertical);
}

void MainWindow::resetLayout()
{
    applyDefaultLayout();
    QSettings().remove("state");
}

void MainWindow::saveLayout()
{
    QSettings s;
    s.setValue("geometry", savePlace());
    s.setValue("state", saveState());
}

void MainWindow::createStatusBar()
{
    m_selectionLabel = new QLabel;
    m_problemLabel = new QLabel;
    m_pointerLabel = new QLabel;
    m_pointerLabel->setMinimumWidth(70);
    statusBar()->setSizeGripEnabled(false);
    statusBar()->addWidget(m_selectionLabel, 1);
    statusBar()->addPermanentWidget(m_problemLabel);
    statusBar()->addPermanentWidget(m_pointerLabel);
}

void MainWindow::refreshIcons()
{
    aNew->setIcon(Icons::get("new"));
    aOpen->setIcon(Icons::get("open"));
    aSave->setIcon(Icons::get("save"));
    aUndo->setIcon(Icons::get("undo"));
    aRedo->setIcon(Icons::get("redo"));
    aCut->setIcon(Icons::get("cut"));
    aCopy->setIcon(Icons::get("copy"));
    aPaste->setIcon(Icons::get("paste"));
    aDelete->setIcon(Icons::get("delete"));
    aFit->setIcon(Icons::get("fit"));
    aDevice->setIcon(Icons::get("device"));
    aSnap->setIcon(Icons::get("snap"));
    for (QAction *a : m_alignActions + m_distributeActions + m_sizeActions + m_parentActions) a->setIcon(Icons::get(a->property("iconName").toString()));
    m_toolbox->rebuild();
    m_outline->rebuild();
    m_scroll->setStyleSheet(QStringLiteral("QScrollArea { background: %1; }").arg(Theme::colors().workspace.name()));
    m_deviceLabel->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::colors().textDim.name()));
    m_canvas->update();
}

void MainWindow::applyTheme(int mode)
{
    ThemeManager::instance().setMode(Theme::Mode(mode));          // the window redraws when it emits themeChanged()
}

// -------------------------------------------------------------------- status

void MainWindow::updateTitle()
{
    for (int i = 0; i < m_tabs->count(); ++i) m_tabs->setTabText(i, tabLabel(i));
    const DeviceSettings &d = m_doc->device();
    const bool reduced = d.format != QLatin1String("argb8888") && d.format != QLatin1String("rgb888");
    m_deviceLabel->setText(reduced ? tr("%1 × %2   %3   ·   preview").arg(d.width).arg(d.height).arg(Quantizer::displayName(d.format))
                                   : tr("%1 × %2   %3").arg(d.width).arg(d.height).arg(Quantizer::displayName(d.format)));
    m_deviceLabel->setToolTip(reduced ? tr("The canvas draws in full color and then reduces the colors to this format. Where a pixel blends two colors, such as the edge of a letter, the device can differ by one step. Export the code to see the exact result.") : QString());
    const bool closable = m_tabs->count() > 1;          // a project always shows a screen
    if (m_tabs->tabsClosable() != closable) m_tabs->setTabsClosable(closable);
    setWindowTitle(QStringLiteral("%1%2 — %3mUI Studio").arg(m_doc->title(), hasUnsavedChanges() ? "*" : "",
                                                             m_project.isOpen() ? m_project.name() + " — " : QString()));
}

void MainWindow::updateStatus()
{
    Node *n = m_session.selected();
    if (n) {
        const QRect r = m_canvas->rectOf(n);
        const QString id = n->attr("id");
        const int count = int(m_session.selection().size());
        m_selectionLabel->setText((count > 1 ? tr("%1 selected, the first is ").arg(count) : QString()) +
                                  tr("%1   %2, %3   %4 × %5")
                                      .arg(!id.isEmpty() ? id : n->tag == QLatin1String("mui") ? QStringLiteral("mUI") : n->tag)
                                      .arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()));
    } else {
        m_selectionLabel->setText(tr("Ready"));
    }
    const QStringList problems = m_canvas->problems();
    m_problemLabel->setText(problems.isEmpty() ? QString() : problems.first());
    aPaste->setEnabled(true);
    const bool has = n && n != m_doc->root();
    for (QAction *a : { aCut, aCopy, aDuplicate, aDelete, aFront, aBack, aForward, aBackward }) a->setEnabled(has);
    updateArrangeActions();
}

void MainWindow::updateArrangeActions()
{
    const Arrange::Available av = Arrange::available(int(m_canvas->arrangeSet(true).size()), int(m_canvas->arrangeSet(false).size()));
    const Arrange::LayoutAvailable lay = Arrange::layoutAvailable(layoutKindOfSelection());
    const bool layoutOnly = m_canvas->arrangeSet(true).isEmpty();
    for (QAction *a : m_alignActions) a->setEnabled(av.align || (layoutOnly && lay.align));
    m_distributeActions[0]->setEnabled(av.distribute || (layoutOnly && lay.distributeHorizontally));
    m_distributeActions[1]->setEnabled(av.distribute || (layoutOnly && lay.distributeVertically));
    for (QAction *a : m_sizeActions) a->setEnabled(av.sameSize);
    const int free = int(m_canvas->arrangeSet(true).size());
    for (QAction *a : m_parentActions) a->setEnabled(free >= 1);
    for (QAction *a : m_gapActions) a->setEnabled(free >= 2);
    aStepRepeat->setEnabled(!m_canvas->arrangeSet(false).isEmpty());
    // A dimmed command says in its tooltip what it needs.
    const QString needFree = tr("Select an element that you place with x and y. A child of a row, column, or grid is placed by its container.");
    auto why = [](QAction *a, const QString &need) {
        if (a->property("baseTip").isNull()) a->setProperty("baseTip", a->toolTip());
        const QString base = a->property("baseTip").toString();
        a->setToolTip(a->isEnabled() ? base : base + QStringLiteral("\n\n") + need);
    };
    for (QAction *a : m_alignActions) why(a, layoutOnly ? tr("Select an element first.") : needFree);
    why(m_distributeActions[0], tr("Select three or more elements that you place with x and y."));
    why(m_distributeActions[1], tr("Select three or more elements that you place with x and y."));
    for (QAction *a : m_sizeActions) why(a, tr("Select two or more elements. The first one that you select is the model."));
    for (QAction *a : m_parentActions) why(a, needFree);
    for (QAction *a : m_gapActions) why(a, tr("Select two or more elements that you place with x and y."));
    why(aStepRepeat, tr("Select an element first."));
    QString reason;
    aGroup->setEnabled(canGroup(&reason));
    why(aGroup, reason);
    aUngroup->setEnabled(canUngroup(&reason));
    why(aUngroup, reason);
}

// The elements that Group takes: every one is placed by x and y, and all of them are in the same container.
bool MainWindow::canGroup(QString *why) const
{
    const QList<Node *> roots = selectionRoots();
    if (roots.isEmpty()) { if (why) *why = tr("Select one or more elements first."); return false; }
    Node *parent = roots[0]->parent;
    for (const Node *n : roots) {
        const TagDef *def = Schema::find(n->tag);
        if (n->parent && Schema::placesChildren(n->parent->tag)) {
            if (why) *why = tr("%1 is in a row, column, or grid, which places its children. Group needs elements that you place with x and y.").arg(n->attr("id").isEmpty() ? n->tag : n->attr("id"));
            return false;
        }
        if (n->parent != parent) { if (why) *why = tr("Select elements that are in the same container."); return false; }
        if (n->tag == QLatin1String("tab") || (def && def->popup)) {
            if (why) *why = tr("A %1 can't be put in a group.").arg(n->tag);
            return false;
        }
    }
    return true;
}

// A group that sits where x and y place it: its children can then be put back in its own container.
bool MainWindow::canUngroup(QString *why) const
{
    const QList<Node *> roots = selectionRoots();
    if (roots.isEmpty()) { if (why) *why = tr("Select a group first."); return false; }
    for (const Node *n : roots) {
        if (!n->isGroup()) { if (why) *why = tr("Select a group: a panel with the background \"none\"."); return false; }
        if (n->parent && Schema::placesChildren(n->parent->tag)) {
            if (why) *why = tr("The group is in a row, column, or grid, which places its children, so the elements could not keep their places.");
            return false;
        }
    }
    return true;
}

// Writes a position or a size of `px` pixels as the element has it: a number stays a number, and a percent stays a percent, of
// `parentDim` now. Returns true if a percent had to be the nearest whole percent, which can move the element by a pixel.
static bool writeLike(Document *doc, Node *n, const char *attr, int px, int parentDim)
{
    const QString cur = n->attr(attr);
    const bool percent = cur.endsWith(QLatin1Char('%'));
    const Arrange::Resolved r = Arrange::valueLike(cur, px, parentDim, true);
    if (percent || n->has(attr) || px != 0) Edit::setAttr(doc, n, attr, r.value);
    return r.rounded;
}

void MainWindow::groupSelection()
{
    QString why;
    if (!canGroup(&why)) { statusBar()->showMessage(why, 6000); return; }
    m_canvas->ensureRendered();
    const QList<Node *> roots = selectionRoots();
    Node *parent = roots[0]->parent;
    // The places now, from the canvas. A child keeps its place on the screen, and what it has in x, y, w, and h changes.
    QHash<Node *, QRect> where;
    QRect box;
    for (Node *n : roots) {
        where.insert(n, m_canvas->rectOf(n));
        box = box.united(where[n]);
    }
    const QRect rel = box.translated(-m_canvas->rectOf(parent).topLeft());
    int top = 0;
    for (Node *n : roots) top = std::max(top, int(parent->children.indexOf(n)));

    m_doc->undo()->beginMacro(tr("Group %n element(s)", nullptr, int(roots.size())));
    Node *g = Edit::add(m_doc, parent, QStringLiteral("panel"), rel.topLeft(), top + 1);
    int rounded = 0;
    if (g) {
        // A name that the exported code and the script can use, and no box. The panel clips its children to its rectangle, and
        // the rectangle is the box around them.
        Edit::setAttrs(m_doc, g, { { "id", m_doc->uniqueId(QStringLiteral("group")) }, { "x", QString::number(rel.x()) }, { "y", QString::number(rel.y()) },
                                   { "w", QString::number(rel.width()) }, { "h", QString::number(rel.height()) }, { "bg", QStringLiteral("none") } }, tr("Group"));
        for (Node *n : roots) Edit::move(m_doc, n, g, int(g->children.size()));
        for (Node *n : roots) {
            const QRect r = where[n];
            rounded += writeLike(m_doc, n, "x", r.x() - box.x(), rel.width());
            rounded += writeLike(m_doc, n, "y", r.y() - box.y(), rel.height());
            for (const char *k : { "w", "h" })
                if (n->attr(k).endsWith(QLatin1Char('%'))) rounded += writeLike(m_doc, n, k, k[0] == 'w' ? r.width() : r.height(), k[0] == 'w' ? rel.width() : rel.height());
        }
    }
    m_doc->undo()->endMacro();
    if (g) m_session.select(g);
    if (rounded) statusBar()->showMessage(tr("%n percent value(s) are a percent of the group now, and the nearest whole percent moves them by a pixel at most.", nullptr, rounded), 8000);
    else if (g) statusBar()->showMessage(tr("Grouped as %1.").arg(g->attr("id")), 5000);
}

void MainWindow::ungroupSelection()
{
    QString why;
    if (!canUngroup(&why)) { statusBar()->showMessage(why, 6000); return; }
    m_canvas->ensureRendered();
    const QList<Node *> groups = selectionRoots();
    // A group that you gave a name or a class, or that has a handler or another value, may be more than a wrapper. Ask before it goes.
    static const QRegularExpression mine(QStringLiteral("^group\\d+$"));
    QList<Node *> keep;
    for (Node *g : groups) {
        QStringList matters;
        for (const Attr &a : g->attrs) {
            if (a.name == QLatin1String("id") ? !mine.match(a.value).hasMatch() : !QStringList { "x", "y", "w", "h", "bg" }.contains(a.name)) matters << a.name;
        }
        if (matters.isEmpty()) continue;
        QMessageBox box(QMessageBox::Question, tr("Ungroup"), tr("%1 has more than a name that Studio gave it: %2.").arg(g->attr("id"), matters.join(", ")), QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, this);
        box.setInformativeText(tr("Remove the panel too, or take the elements out and keep the panel?"));
        box.setButtonText(QMessageBox::Yes, tr("Remove the panel"));
        box.setButtonText(QMessageBox::No, tr("Keep the panel"));
        const int choice = box.exec();
        if (choice == QMessageBox::No) keep << g;
        else if (choice != QMessageBox::Yes) return;
    }
    QList<Node *> out;
    int rounded = 0;
    m_doc->undo()->beginMacro(tr("Ungroup"));
    for (Node *g : groups) {
        Node *parent = g->parent;
        const QRect pr = m_canvas->rectOf(parent);
        QList<Node *> kids;
        QHash<Node *, QRect> where;
        for (Node *k : g->children)
            if (k->isElement()) { kids << k; where.insert(k, m_canvas->rectOf(k)); }
        int at = int(g->indexInParent());
        for (Node *k : kids) Edit::move(m_doc, k, parent, ++at);
        for (Node *k : kids) {
            const QRect r = where[k];
            rounded += writeLike(m_doc, k, "x", r.x() - pr.x(), pr.width());
            rounded += writeLike(m_doc, k, "y", r.y() - pr.y(), pr.height());
            for (const char *a : { "w", "h" })
                if (k->attr(a).endsWith(QLatin1Char('%'))) rounded += writeLike(m_doc, k, a, a[0] == 'w' ? r.width() : r.height(), a[0] == 'w' ? pr.width() : pr.height());
        }
        out << kids;
        if (!keep.contains(g)) Edit::remove(m_doc, { g });
    }
    m_doc->undo()->endMacro();
    m_session.setSelection(out);
    if (rounded) statusBar()->showMessage(tr("%n percent value(s) are a percent of the container now, and the nearest whole percent moves them by a pixel at most.", nullptr, rounded), 8000);
}


// The kind of container that every selected element is a child of, or None if they are free, or in different places.
Arrange::LayoutKind MainWindow::layoutKindOfSelection() const
{
    Node *container = layoutContainerOfSelection();
    if (!container) return Arrange::LayoutKind::None;
    return container->tag == "row" ? Arrange::LayoutKind::Row : container->tag == "column" ? Arrange::LayoutKind::Column : Arrange::LayoutKind::Grid;
}

Node *MainWindow::layoutContainerOfSelection() const
{
    Node *container = nullptr;
    const QList<Node *> set = m_canvas->arrangeSet(false);
    if (set.isEmpty()) return nullptr;
    for (Node *n : set) {
        if (!n->parent || !Schema::placesChildren(n->parent->tag)) return nullptr;
        if (container && container != n->parent) return nullptr;
        container = n->parent;
    }
    return container;
}

// Writes what an Align or Distribute command means for children of a row, column, or grid. Returns false if it means nothing there.
bool MainWindow::arrangeInLayout(QAction *action)
{
    Node *container = layoutContainerOfSelection();
    if (!container) return false;
    const Arrange::LayoutKind kind = layoutKindOfSelection();
    const int index = int(m_alignActions.indexOf(action));
    if (index >= 0) {
        static const Arrange::AlignMode modes[] = { Arrange::AlignMode::Left, Arrange::AlignMode::HCenter, Arrange::AlignMode::Right,
                                                    Arrange::AlignMode::Top, Arrange::AlignMode::VCenter, Arrange::AlignMode::Bottom };
        const Arrange::AlignMode mode = modes[index];
        const QString text = action->text().remove('&');
        if (kind == Arrange::LayoutKind::Grid) {
            const QList<Node *> set = m_canvas->arrangeSet(false);
            m_doc->undo()->beginMacro(text);
            // The runtime places a grid child only when it has a row or a col, and ignores `cell` otherwise. So the command writes
            // both, with 0 for the one that is missing, which is what the runtime reads for it.
            for (Node *n : set)
                Edit::setAttrs(m_doc, n, { { "row", n->has("row") ? n->attr("row") : QStringLiteral("0") },
                                           { "col", n->has("col") ? n->attr("col") : QStringLiteral("0") },
                                           { "cell", Arrange::gridCell(n->attr("cell"), mode) } }, text);
            m_doc->undo()->endMacro();
            return true;
        }
        const Arrange::ContainerSetting s = Arrange::flexAlign(kind, mode);
        if (!s.isSet()) return false;
        Edit::setAttr(m_doc, container, s.attr, s.value, text);
        return true;
    }
    const int d = int(m_distributeActions.indexOf(action));
    if (d >= 0) {
        const Arrange::ContainerSetting s = Arrange::flexDistribute(kind, d == 0 ? Arrange::Axis::Horizontal : Arrange::Axis::Vertical);
        if (!s.isSet()) return false;
        Edit::setAttr(m_doc, container, s.attr, s.value, action->text().remove('&'));
        return true;
    }
    return false;
}

QAction *MainWindow::makeParent(const QString &text, const char *icon, const QKeySequence &key, const QString &tip,
                                const std::function<QRect(const QRect &, const QRect &)> &fn)
{
    auto *a = new QAction(text, this);
    a->setShortcut(key);
    a->setProperty("iconName", QString::fromLatin1(icon));
    a->setToolTip(QStringLiteral("%1 (%2)\n%3").arg(QString(text).remove('&'), key.toString(QKeySequence::NativeText), tip));
    a->setEnabled(false);
    connect(a, &QAction::triggered, this, [this, a, fn] { arrangeInParent(a->text().remove('&'), fn); });
    return a;
}

QAction *MainWindow::makeArrange(const QString &text, const char *icon, const QKeySequence &key, const QString &tip,
                                 const std::function<QList<QRect>(const QList<QRect> &, const QRect &)> &fn, bool freeOnly)
{
    auto *a = new QAction(text, this);
    a->setShortcut(key);
    a->setProperty("iconName", QString::fromLatin1(icon));
    a->setProperty("arrangeKey", key.toString());
    a->setToolTip(QStringLiteral("%1 (%2)\n%3").arg(QString(text).remove('&'), key.toString(QKeySequence::NativeText), tip));
    a->setEnabled(false);
    connect(a, &QAction::triggered, this, [this, a, fn, freeOnly] {
        // Children of a row, column, or grid: the container takes the setting.
        if (m_canvas->arrangeSet(true).isEmpty() && arrangeInLayout(a)) return;
        arrangeSelection(a->text().remove('&'), freeOnly, true, fn);
    });
    return a;
}

void MainWindow::arrangeSelection(const QString &text, bool freeOnly, bool toParent,
                                  const std::function<QList<QRect>(const QList<QRect> &, const QRect &)> &fn)
{
    const QList<Node *> set = m_canvas->arrangeSet(freeOnly);
    if (set.isEmpty()) return;
    QList<QRect> before;
    for (Node *n : set) before << m_canvas->rectOf(n);
    QRect to;
    if (toParent && set.size() == 1 && set[0]->parent) to = m_canvas->rectOf(set[0]->parent);
    writeRects(text, set, before, fn(before, to));
}

void MainWindow::writeRects(const QString &text, const QList<Node *> &set, const QList<QRect> &before, const QList<QRect> &after)
{
    int changed = 0, keptPercent = 0;
    for (int i = 0; i < set.size(); ++i) if (after[i] != before[i]) ++changed;
    if (!changed) return;
    if (changed > 1) m_doc->undo()->beginMacro(text);
    for (int i = 0; i < set.size(); ++i) {
        if (after[i] == before[i]) continue;
        Node *n = set[i];
        const QRect pr = n->parent ? m_canvas->rectOf(n->parent) : QRect();
        QList<std::pair<QString, std::optional<QString>>> ch;
        // A percent stays a percent. When no whole percent gives the number of pixels, the value stays as it was.
        auto put = [&](const char *k, int px) {
            bool k2 = false;
            const QString v = m_canvas->valueFor(n, k, px, false, &k2);
            if (k2) ++keptPercent;
            else ch.append({ k, v });
        };
        if (after[i].topLeft() != before[i].topLeft() && !(n->parent && Schema::placesChildren(n->parent->tag))) {
            if (after[i].x() != before[i].x()) put("x", after[i].x() - pr.x());
            if (after[i].y() != before[i].y()) put("y", after[i].y() - pr.y());
        }
        if (after[i].size() != before[i].size()) {
            if (after[i].width() != before[i].width()) put("w", after[i].width());
            if (after[i].height() != before[i].height()) put("h", after[i].height());
        }
        if (!ch.isEmpty()) Edit::setAttrs(m_doc, n, ch, text);
    }
    if (changed > 1) m_doc->undo()->endMacro();
    if (keptPercent) statusBar()->showMessage(tr("%n value(s) in percent could not be set exactly, and stay as they were.", nullptr, keptPercent), 8000);
}


// Project Properties on its Target tab, with a preset chosen, for a picture.
QDialog *MainWindow::targetDialog(const QString &preset)
{
    auto *d = new ProjectPropertiesDialog(&m_project, 3, this);
    d->setObjectName("targetDialog");
    if (auto *box = d->findChild<QComboBox *>("targetPreset")) {
        box->setCurrentIndex(qMax(0, box->findData(preset)));
        emit box->activated(box->currentIndex());
    }
    return d;
}

// The box of Step and Repeat. The caller runs it and deletes it.
QDialog *MainWindow::stepDialog()
{
    auto *d = new QDialog(this);
    d->setObjectName("stepDialog");
    d->setWindowTitle(tr("Step and Repeat"));
    auto *form = new QFormLayout(d);
    auto spin = [&](const char *name, int v, int lo, int hi) {
        auto *s = new QSpinBox;
        s->setObjectName(name);
        s->setRange(lo, hi);
        s->setValue(v);
        return s;
    };
    // The last values are kept between runs, and a run for a picture has settings of its own.
    QSettings last;
    m_lastStepDx = last.value("arrange/stepDx", m_lastStepDx).toInt();
    m_lastStepDy = last.value("arrange/stepDy", m_lastStepDy).toInt();
    QSpinBox *dx = spin("stepDx", m_lastStepDx, -4096, 4096), *dy = spin("stepDy", m_lastStepDy, -4096, 4096);
    dx->setSuffix(tr(" px"));
    dy->setSuffix(tr(" px"));
    form->addRow(tr("Copies:"), spin("stepCount", last.value("arrange/stepCount", 3).toInt(), 1, 99));
    form->addRow(tr("Step across:"), dx);
    form->addRow(tr("Step down:"), dy);
    auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(box);
    connect(box, &QDialogButtonBox::accepted, d, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, d, &QDialog::reject);
    return d;
}

// For pictures: runs a command by its text, such as "Center in Parent".
bool MainWindow::runCommand(const QString &text)
{
    for (QAction *a : findChildren<QAction *>())
        if (a->text().remove('&').remove(QStringLiteral("…")) == text && a->isEnabled()) { a->trigger(); return true; }
    return false;
}

void MainWindow::arrangeInParent(const QString &text, const std::function<QRect(const QRect &, const QRect &)> &fn)
{
    const QList<Node *> set = m_canvas->arrangeSet(true);
    QList<Node *> used;
    QList<QRect> before, after;
    for (Node *n : set) {
        if (!n->parent) continue;
        used << n;
        before << m_canvas->rectOf(n);
        after << fn(before.last(), m_canvas->rectOf(n->parent));
    }
    writeRects(text, used, before, after);
}

void MainWindow::setGapOfSelection(Arrange::Axis axis, int gap)
{
    const QList<Node *> set = m_canvas->arrangeSet(true);
    if (set.size() < 2) return;
    QList<QRect> before;
    for (Node *n : set) before << m_canvas->rectOf(n);
    writeRects(tr("Set gap"), set, before, Arrange::setGaps(before, axis, gap));
}

void MainWindow::stepAndRepeat(int count, int dx, int dy)
{
    QList<Node *> set = m_session.selection();
    set.removeAll(m_doc->root());
    if (set.isEmpty() || count < 1) return;
    m_canvas->ensureRendered();                 // a percent starts from where the canvas shows it
    QList<Node *> copies, previous = set;
    int keptPercent = 0;
    m_doc->undo()->beginMacro(tr("Step and repeat"));
    for (int k = 1; k <= count; ++k) {
        const QPoint off = Arrange::stepOffset(k, dx, dy);
        // Each step copies the step before it, so the copies come one after the other in the file and the last is on top.
        QList<Node *> step;
        for (int i = 0; i < set.size(); ++i) {
            Node *n = set[i];
            Node *c = Edit::duplicate(m_doc, previous[i]);
            if (!c) { step << previous[i]; continue; }
            // A copy starts from the position of the original, because duplicate() moves it by 8. A container places its own children.
            if (!(n->parent && Schema::placesChildren(n->parent->tag))) {
                const QRect r = m_canvas->rectOf(n), pr = n->parent ? m_canvas->rectOf(n->parent) : QRect();
                bool kept = false;
                // A number is offset as it is. A percent is offset from where the canvas shows the element.
                auto base = [&](const char *k, int shown) { bool ok = false; const int v = n->attr(k).toInt(&ok); return ok ? v : shown; };
                if (n->has("x")) Edit::setAttr(m_doc, c, "x", m_canvas->valueFor(c, "x", base("x", r.x() - pr.x()) + off.x(), false, &kept), {});
                if (n->has("y")) Edit::setAttr(m_doc, c, "y", m_canvas->valueFor(c, "y", base("y", r.y() - pr.y()) + off.y(), false, &kept), {});
                if (kept) ++keptPercent;
            }
            step << c;
            copies << c;
        }
        previous = step;
    }
    m_doc->undo()->endMacro();
    if (keptPercent) statusBar()->showMessage(tr("%n copy position(s) in percent could not be offset by a whole percent, and stay on the original.", nullptr, keptPercent), 8000);
    m_session.setSelection(copies);
}


// --------------------------------------------------------------------- files

// ---------------------------------------------------------------------- tabs
//
// Each open screen is a Document of its own, with its own undo history. The undo
// group makes Undo and Redo act on the screen that is shown.

static Document *blankDocument()
{
    auto *d = new Document;
    d->reset(new Node("mui"), DeviceSettings());
    d->markSaved();
    return d;
}

// The data of a tab that holds a script.
static QString scriptTabData(const QString &key, quint64 uid) { return QStringLiteral("script|%1|%2").arg(key).arg(uid); }
static bool isScriptTab(const QString &data) { return data.startsWith(QLatin1String("script|")); }
static bool isSharedTab(const QString &data) { return data.startsWith(QLatin1String("shared|")); }
static QString scriptTabKey(const QString &data) { return data.mid(7, data.lastIndexOf(QLatin1Char('|')) - 7); }
static quint64 scriptTabUid(const QString &data) { return data.mid(data.lastIndexOf(QLatin1Char('|')) + 1).toULongLong(); }

int MainWindow::tabFor(const QString &key) const
{
    for (int i = 0; i < m_tabs->count(); ++i)
        if (m_tabs->tabData(i).toString() == key) return i;
    return -1;
}

Document *MainWindow::adopt(const QString &key, Document *d)
{
    m_docs.insert(key, d);
    m_undoGroup.addStack(d->undo());
    connect(d, &Document::titleChanged, this, &MainWindow::updateTitle);
    connect(d, &Document::deviceChanged, this, &MainWindow::updateTitle);
    connect(d->undo(), &QUndoStack::indexChanged, this, [this, d] { if (d == m_doc) m_undoGroup.setActiveStack(d->undo()); });
    connect(d->undo(), &QUndoStack::cleanChanged, this, &MainWindow::updateTitle);
    return d;
}

void MainWindow::showDoc(const QString &key)
{
    m_doc = m_docs.value(key);
    m_screen = key;
    m_undoGroup.setActiveStack(m_doc->undo());
    m_session.setDocument(m_doc);
    m_session.select(m_doc->root());
}

// Call it after the session shows another document, because the session still points at this one until then.
void MainWindow::release(Document *d)
{
    m_undoGroup.removeStack(d->undo());
    delete d;
}

// A document for one screen of the project.
Document *MainWindow::loadDocument(const QString &name)
{
    XmlResult r = XmlIO::parse(m_project.screenXml(name));
    if (!r.ok()) {
        QMessageBox::warning(this, tr("Open Screen"), tr("Couldn't open %1.\n\n%2").arg(name, tr("Line %1: %2").arg(r.errorLine).arg(r.error)));
        return nullptr;
    }
    auto *d = new Document;
    d->reset(r.root.release(), r.device);
    d->setPath(name);                      // a screen's path is its name
    d->markSaved();
    return d;
}

// Writes the open documents into the project, which asks for this before it reads its screens.
void MainWindow::collectScreens()
{
    if (m_replacing) return;                     // the documents belong to the project that is closing
    for (auto it = m_docs.cbegin(); it != m_docs.cend(); ++it)
        if (m_project.has(it.key())) m_project.screenText.insert(it.key(), XmlIO::writeFragment(it.value()->root(), 0));
}

// Closes every document and shows the first screen of the project.
void MainWindow::showProject()
{
    const QList<Document *> old = m_docs.values();
    Document *d = nullptr;
    QString key;
    for (const QString &s : std::as_const(m_project.screens)) {
        d = loadDocument(s);
        if (d) { key = s; break; }
    }
    if (!d) {
        key = addBlankScreen();
        d = loadDocument(key);
        if (!d) d = blankDocument();
    }
    m_docs.clear();
    m_switching = true;
    while (m_tabs->count()) m_tabs->removeTab(0);
    adopt(key, d);
    showDoc(key);
    const int i = m_tabs->addTab(key);
    m_tabs->setTabData(i, key);
    m_switching = false;
    for (Document *o : old) release(o);
    m_replacing = false;
    m_globalPage->reload();
    m_boardPage->reload();
    m_center->setCurrentWidget(m_scroll);
    syncDeviceFromProject();
    m_explorer->setCurrentScreen(key);
    updateTitle();
    updateStatus();
    QTimer::singleShot(150, this, [this] { fit(); });
}

// After a change to the project: the documents of screens that are gone close, and one screen stays shown.
void MainWindow::reconcileScreens()
{
    if (m_replacing || !m_explorer || m_project.screens.isEmpty()) return;     // a project always has one
    QList<Document *> gone;
    m_switching = true;
    for (const QString &key : m_docs.keys()) {
        if (m_project.has(key)) continue;
        const int tab = tabFor(key);
        if (tab >= 0) m_tabs->removeTab(tab);
        for (int i = m_tabs->count() - 1; i >= 0; --i)         // and its scripts
            if (isScriptTab(m_tabs->tabData(i).toString()) && scriptTabKey(m_tabs->tabData(i).toString()) == key) m_tabs->removeTab(i);
        gone << m_docs.take(key);
    }
    m_switching = false;
    if (gone.isEmpty()) return;
    if (!m_docs.contains(m_screen)) {
        if (firstScreenTab() >= 0) {
            showTab(firstScreenTab());
        } else {
            const QString first = m_project.screens.value(0);
            Document *d = m_docs.value(first);
            if (!d) {
                d = loadDocument(first);
                if (!d) d = blankDocument();
                adopt(first, d);
            }
            showDoc(first);
            m_switching = true;
            m_tabs->setTabData(m_tabs->addTab(first), first);
            m_switching = false;
        }
        m_explorer->setCurrentScreen(m_screen);
    }
    for (Document *d : gone) release(d);
    syncDeviceFromProject();
    updateStatus();
}

// The documents and tabs take the new name of a screen.
void MainWindow::screenRenamed(const QString &from, const QString &to)
{
    for (Document *d : std::as_const(m_docs)) Project::retarget(d->root(), from, to);
    Document *d = m_docs.take(from);
    if (!d) return;
    m_docs.insert(to, d);
    const int tab = tabFor(from);
    if (tab >= 0) m_tabs->setTabData(tab, to);
    for (int i = 0; i < m_tabs->count(); ++i) {           // the tabs of its scripts
        const QString data = m_tabs->tabData(i).toString();
        if (isScriptTab(data) && scriptTabKey(data) == from) m_tabs->setTabData(i, scriptTabData(to, scriptTabUid(data)));
    }
    if (m_screen == from) m_screen = to;
    d->setPath(to);
    m_explorer->setCurrentScreen(m_screen);
    if (d == m_doc) m_session.select(m_doc->root());
    updateTitle();
}

void MainWindow::switchTo(int index)
{
    if (m_switching || index < 0) return;
    showTab(index);
    updateTitle();
    updateStatus();
}

// Shows what a tab holds: a screen on the design surface, or a script in the editor, with its screen open behind it.
void MainWindow::showTab(int index)
{
    if (index < 0) return;
    const QString data = m_tabs->tabData(index).toString();
    if (isSharedTab(data)) {
        m_center->setCurrentWidget(data == QLatin1String("shared|board") ? static_cast<QWidget *>(m_boardPage) : m_globalPage);
        return;
    }
    const QString key = isScriptTab(data) ? scriptTabKey(data) : data;
    if (!m_docs.contains(key)) return;
    if (key != m_screen || !m_doc) {
        showDoc(key);
        m_explorer->setCurrentScreen(key);
    }
    if (!isScriptTab(data)) {
        m_center->setCurrentWidget(m_scroll);
        QTimer::singleShot(0, this, [this] { fit(); });
        return;
    }
    Node *n = m_doc->find(scriptTabUid(data));
    if (!n) { pruneScriptTabs(); return; }
    m_switching = true;                      // selecting the script asks to open its tab
    m_session.select(n);
    m_switching = false;
    m_center->setCurrentWidget(m_scriptPanel);
    m_scriptPanel->editor()->setFocus();
}

// The first tab of a screen. A project always has one.
int MainWindow::firstScreenTab() const
{
    for (int i = 0; i < m_tabs->count(); ++i) {
        const QString data = m_tabs->tabData(i).toString();
        if (!isScriptTab(data) && !isSharedTab(data)) return i;
    }
    return -1;
}

// What a tab says: the name of a screen, or the name of a script with braces before it, and a dot if it has changes.
QString MainWindow::tabLabel(int index) const
{
    const QString data = m_tabs->tabData(index).toString();
    if (isSharedTab(data)) {
        const SharedScriptPage *p = data == QLatin1String("shared|board") ? m_boardPage : m_globalPage;
        m_tabs->setTabToolTip(index, tr("A file that every screen shares"));
        return QStringLiteral("{ } ") + p->title() + (p->isModified() ? QStringLiteral(" ●") : QString());
    }
    const bool script = isScriptTab(data);
    const QString key = script ? scriptTabKey(data) : data;
    const Document *d = m_docs.value(key);
    if (!d) return key;
    if (!script) return d->title() + (d->isModified() ? QStringLiteral(" ●") : QString());
    const Node *n = d->find(scriptTabUid(data));
    QString name = n ? n->attr(QStringLiteral("name")) : QString();
    if (name.isEmpty()) name = tr("script");
    m_tabs->setTabToolTip(index, tr("A script of %1").arg(d->title()));
    return QStringLiteral("{ } ") + name + QStringLiteral(" · ") + d->title() + (d->isModified() ? QStringLiteral(" ●") : QString());
}

// Closing a tab only puts the screen or the script away. Its changes are part of the project, and Save writes them.
void MainWindow::closeTab(int index)
{
    if (index < 0) return;
    const QString data = m_tabs->tabData(index).toString();
    const bool screen = !isScriptTab(data) && !isSharedTab(data);
    int screens = 0;
    for (int i = 0; i < m_tabs->count(); ++i) screens += !isScriptTab(m_tabs->tabData(i).toString()) && !isSharedTab(m_tabs->tabData(i).toString());
    if (screen && screens < 2) return;                       // a project always shows a screen
    m_switching = true;
    m_tabs->removeTab(index);
    if (screen)                                                // the scripts of a screen go with it
        for (int i = m_tabs->count() - 1; i >= 0; --i)
            if (isScriptTab(m_tabs->tabData(i).toString()) && scriptTabKey(m_tabs->tabData(i).toString()) == data) m_tabs->removeTab(i);
    m_switching = false;
    showTab(m_tabs->currentIndex());
    m_explorer->setCurrentScreen(m_screen);
    updateTitle();
    updateStatus();
}

// Opens the tab of a script of the screen on show, next to the tabs of that screen, or shows the one that is open.
void MainWindow::openScriptTab(Node *script)
{
    if (m_switching || !script || !m_doc) return;
    const QString data = scriptTabData(m_screen, script->uid);
    int i = tabFor(data);
    m_switching = true;
    if (i < 0) {
        int at = qMax(0, tabFor(m_screen)) + 1;
        while (at < m_tabs->count() && isScriptTab(m_tabs->tabData(at).toString()) && scriptTabKey(m_tabs->tabData(at).toString()) == m_screen) ++at;
        i = m_tabs->insertTab(at, QString());
        m_tabs->setTabData(i, data);
    }
    m_tabs->setCurrentIndex(i);
    m_switching = false;
    m_center->setCurrentWidget(m_scriptPanel);
    updateTitle();
    m_scriptPanel->editor()->setFocus();
}

void MainWindow::openSharedTab(bool board)
{
    if (!m_project.isOpen()) return;
    const QString data = board ? QStringLiteral("shared|board") : QStringLiteral("shared|global");
    int i = tabFor(data);
    m_switching = true;
    if (i < 0) {
        i = m_tabs->addTab(QString());
        m_tabs->setTabData(i, data);
    }
    m_tabs->setCurrentIndex(i);
    m_switching = false;
    showTab(i);
    updateTitle();
}

// F4: from a screen to its script, and from a script back to its screen.
void MainWindow::toggleScript()
{
    const QString data = m_tabs->tabData(m_tabs->currentIndex()).toString();
    if (isScriptTab(data)) {
        const int screen = tabFor(scriptTabKey(data));
        if (screen >= 0) m_tabs->setCurrentIndex(screen);
        return;
    }
    if (isSharedTab(data)) {
        if (firstScreenTab() >= 0) m_tabs->setCurrentIndex(tabFor(m_screen) >= 0 ? tabFor(m_screen) : firstScreenTab());
        return;
    }
    // The script of this screen that you had open last, or else the first.
    for (int i = m_tabs->currentIndex() + 1; i < m_tabs->count() && isScriptTab(m_tabs->tabData(i).toString()); ++i)
        if (scriptTabKey(m_tabs->tabData(i).toString()) == m_screen) { m_tabs->setCurrentIndex(i); return; }
    const QList<Node *> scripts = scriptsOf(m_screen);
    if (scripts.isEmpty()) addScript(m_screen);                // a screen without a script gets one
    else openScriptTab(scripts.first());
}

// A script that is gone, because it was removed or an Add was undone, loses its tab. The tab takes a new name too.
void MainWindow::pruneScriptTabs()
{
    if (m_switching || m_replacing || !m_tabs) return;
    bool current = false;
    m_switching = true;
    for (int i = m_tabs->count() - 1; i >= 0; --i) {
        const QString data = m_tabs->tabData(i).toString();
        if (!isScriptTab(data)) continue;
        const Document *d = m_docs.value(scriptTabKey(data));
        if (d && d->find(scriptTabUid(data))) continue;
        current = current || i == m_tabs->currentIndex();
        m_tabs->removeTab(i);
    }
    m_switching = false;
    if (current) showTab(m_tabs->currentIndex());
    updateTitle();
}

bool MainWindow::saveSharedScripts()
{
    for (SharedScriptPage *p : { m_globalPage, m_boardPage })
        if (p->isModified() && !p->save()) return false;
    return true;
}

bool MainWindow::hasUnsavedChanges() const
{
    for (const Document *d : m_docs)
        if (d->isModified()) return true;
    if (m_globalPage && (m_globalPage->isModified() || m_boardPage->isModified())) return true;
    return m_project.isModified();
}

// ------------------------------------------------------------------- untitled projects

// Adds a screen with no elements, under a name that is free.
QString MainWindow::addBlankScreen()
{
    const QString name = m_project.freeScreenName(QStringLiteral("main"));
    m_project.screens << name;
    m_project.screenText.insert(name, Project::blankScreen());
    return name;
}

// A name for a screen is a word for people: no path characters or dots, and no other screen has it.
bool MainWindow::checkScreenName(const QString &name, const QString &title)
{
    static const QRegularExpression bad(QStringLiteral("[\\\\/:*?\"<>|.]"));
    QString problem;
    if (name.isEmpty()) problem = tr("Give the screen a name.");
    else if (name.startsWith(QLatin1Char('#'))) problem = tr("A screen name can't start with #.");
    else if (name.contains(bad)) problem = tr("A screen name can't contain \\ / : * ? \" < > | or a period.");
    else if (m_project.screens.contains(name, Qt::CaseInsensitive)) problem = tr("A screen with this name already exists.");
    if (!problem.isEmpty()) QMessageBox::warning(this, title, problem);
    return problem.isEmpty();
}

bool MainWindow::renameScreen(const QString &from, const QString &to)
{
    if (from == to || !m_project.has(from)) return false;
    if (Project::isTemplate(from)) {
        const QString problem = m_project.templateNameProblem(Project::templateName(to));
        if (!problem.isEmpty()) {
            QMessageBox::warning(this, tr("Rename Template"), problem);
            return false;
        }
    } else
    // A change of case only is not another screen.
    if (from.compare(to, Qt::CaseInsensitive) != 0 && !checkScreenName(to, tr("Rename Screen"))) return false;
    m_project.renameScreen(from, to);
    m_undoGroup.setActiveStack(m_project.undo());
    return true;
}

QString MainWindow::duplicateScreen(const QString &name)
{
    if (!m_project.has(name)) return QString();
    const bool isTemplate = Project::isTemplate(name);
    QString copy = isTemplate ? name : m_project.freeScreenName(name);
    for (int n = 2; isTemplate && m_project.templates.contains(copy); ++n) copy = name + QString::number(n);
    m_project.edit(isTemplate ? tr("Duplicate template") : tr("Duplicate screen"), [&](Project &p) {
        QStringList &list = isTemplate ? p.templates : p.screens;
        list.insert(list.indexOf(name) + 1, copy);
        p.screenText.insert(copy, p.screenText.value(name));
    });
    openScreen(copy);
    return copy;
}

// A new project: one screen and the global script, in a temporary folder until you save it.
void MainWindow::createUntitled()
{
    m_replacing = true;                 // showProject() ends it
    auto dir = std::make_unique<QTemporaryDir>();
    m_project.create(dir->filePath(QStringLiteral("untitled.muiproj")), tr("Untitled"));
    addBlankScreen();
    QFile global(m_project.resolve(QStringLiteral("global.muis")));
    if (global.open(QIODevice::WriteOnly)) {
        global.write("// Variables and functions that every screen can use.\n");
        m_project.globalScript = QStringLiteral("global.muis");
    }
    global.close();
    m_draft = std::move(dir);
    saveProject();
    m_draftStart = draftFiles();
}

QMap<QString, QByteArray> MainWindow::draftFiles() const
{
    QMap<QString, QByteArray> files;
    QDirIterator it(m_draft->path(), QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        QFile f(it.next());
        if (f.open(QIODevice::ReadOnly)) files.insert(f.fileName(), f.readAll());
    }
    return files;
}

bool MainWindow::hasUntitledWork()
{
    m_project.collect();
    return hasUnsavedChanges() || draftFiles() != m_draftStart;
}

// Asks about unsaved work before the project closes. False means that you cancelled.
bool MainWindow::confirmLeave()
{
    if (!isUntitled()) return maybeSaveProject();
    if (!hasUntitledWork()) return true;
    const auto r = QMessageBox::question(this, tr("mUI Studio"), tr("Save the untitled project?"),
                                         QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (r == QMessageBox::Cancel) return false;
    return r == QMessageBox::Discard || saveAs();
}

// The build and the exports write next to the project, so it needs a folder of yours first.
bool MainWindow::requireSaved() { return (!isUntitled() || saveAs()) && saveSharedScripts(); }

void MainWindow::newProject()
{
    if (!confirmLeave()) return;
    createUntitled();
    showProject();
}

// ------------------------------------------------------------------- recent

QStringList MainWindow::recentProjects()
{
    QStringList list = QSettings().value("recent/projects").toStringList();
    list.removeIf([](const QString &p) { return !isProjectPath(p); });       // older versions listed screens too
    return list;
}

void MainWindow::addRecent(const QString &path)
{
    const QString p = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    QStringList list = recentProjects();
    list.removeAll(p);
    list.prepend(p);
    while (list.size() > kRecentMax) list.removeLast();
    QSettings().setValue("recent/projects", list);
    rebuildRecentMenu();
}

void MainWindow::clearRecent()
{
    QSettings().remove("recent/projects");
    rebuildRecentMenu();
}

bool MainWindow::openRecent(const QString &path)
{
    if (!QFileInfo::exists(path)) {
        QStringList list = recentProjects();
        list.removeAll(path);
        QSettings().setValue("recent/projects", list);
        rebuildRecentMenu();
        QMessageBox::warning(this, tr("Open Recent"), tr("%1 isn't there any more, so it is off the list.").arg(QDir::toNativeSeparators(path)));
        return false;
    }
    if (!confirmLeave()) return false;
    return openFile(path);
}

// A file that is gone stays in the list, in italics and marked, so that you see why it doesn't open. Choosing it takes it off.
void MainWindow::rebuildRecentMenu()
{
    if (!m_recentMenu) return;
    m_recentMenu->clear();
    const QStringList list = recentProjects();
    int n = 0;
    for (const QString &p : list) {
        const bool missing = !QFileInfo::exists(p);
        QAction *a = m_recentMenu->addAction(QStringLiteral("&%1  %2%3").arg(++n % 10).arg(QFileInfo(p).fileName(), missing ? tr("  (missing)") : QString()));
        a->setToolTip(QDir::toNativeSeparators(p));
        a->setStatusTip(QDir::toNativeSeparators(p));
        if (missing) {
            QFont f = a->font();
            f.setItalic(true);
            a->setFont(f);
        }
        connect(a, &QAction::triggered, this, [this, p] { openRecent(p); });
    }
    if (list.isEmpty()) m_recentMenu->addAction(tr("(none)"))->setEnabled(false);
    m_recentMenu->addSeparator();
    QAction *clear = m_recentMenu->addAction(tr("&Clear Recent"), this, [this] { clearRecent(); });
    clear->setEnabled(!list.isEmpty());
}

QString MainWindow::projectFilter() { return tr("mUI Studio projects (*.muiproj *.mguiproj)"); }

QString MainWindow::openFilter()
{
    return projectFilter() + QStringLiteral(";;") + tr("All files (*)");
}

QString MainWindow::withProjectSuffix(const QString &path)
{
    return isProjectPath(path) ? path : path + QStringLiteral(".muiproj");
}

bool MainWindow::openFile(const QString &path)
{
    return openProjectFile(path);
}

void MainWindow::open()
{
    if (!confirmLeave()) return;
    const QString path = QFileDialog::getOpenFileName(this, tr("Open Project"), QSettings().value("dir").toString(), openFilter());
    if (path.isEmpty()) return;
    QSettings().setValue("dir", QFileInfo(path).absolutePath());
    openFile(path);
}

bool MainWindow::save() { return isUntitled() ? saveAs() : saveProject(); }

bool MainWindow::saveAs()
{
    const QString name = isUntitled() ? QString() : QStringLiteral("/") + m_project.name();
    const QString p = QFileDialog::getSaveFileName(this, tr("Save Project As"), QSettings().value("dir").toString() + name, projectFilter());
    if (p.isEmpty()) return false;
    QSettings().setValue("dir", QFileInfo(p).absolutePath());
    return saveProjectTo(withProjectSuffix(p));
}

// Saves the project, which holds its screens, and its files in the folder of `projectPath`. Files outside the old project folder
// stay where they are.
bool MainWindow::saveProjectTo(const QString &projectPath)
{
    const QDir from(m_project.dir()), to = QFileInfo(projectPath).absoluteDir();
    const bool moving = QDir::cleanPath(from.absolutePath()) != QDir::cleanPath(to.absolutePath());
    const auto inside = [](const QString &rel) { return !rel.isEmpty() && !QDir::isAbsolutePath(rel) && !rel.startsWith(QLatin1String("..")); };
    const auto mapped = [&](const QString &rel) {
        if (!moving || rel.isEmpty() || inside(rel) || QDir::isAbsolutePath(rel)) return rel;
        return to.relativeFilePath(QDir::cleanPath(from.filePath(rel)));
    };

    if (!saveSharedScripts()) return false;
    m_project.collect();
    QStringList files{ m_project.globalScript, m_project.boardFile };
    for (const Resource &r : std::as_const(m_project.resources)) files << r.source;
    files << m_project.assetFiles();               // those that aren't set up go too
    files.removeDuplicates();
    files.removeIf([&](const QString &f) { return !moving || !inside(f) || !QFileInfo::exists(from.filePath(f)); });

    // Nothing of yours is written over.
    QStringList taken;
    for (const QString &f : std::as_const(files)) {
        QFile a(from.filePath(f)), b(to.filePath(f));
        if (b.exists() && (!a.open(QIODevice::ReadOnly) || !b.open(QIODevice::ReadOnly) || a.readAll() != b.readAll())) taken << f;
    }
    if (!taken.isEmpty()) {
        QMessageBox::warning(this, tr("Save Project"), tr("That folder already has other files with these names: %1. Pick another folder.").arg(taken.join(QStringLiteral(", "))));
        return false;
    }
    for (const QString &f : std::as_const(files)) {
        to.mkpath(QFileInfo(f).path());
        if (!QFileInfo::exists(to.filePath(f)) && !QFile::copy(from.filePath(f), to.filePath(f))) {
            QMessageBox::warning(this, tr("Save Project"), tr("Couldn't write %1.").arg(QDir::toNativeSeparators(to.filePath(f))));
            return false;
        }
    }

    const QString oldName = QFileInfo(m_project.path()).completeBaseName();
    if (isUntitled() || m_project.name() == oldName) m_project.setName(QFileInfo(projectPath).completeBaseName());
    bool renamed = false;
    const auto move = [&](QString &rel) {
        const QString next = mapped(rel);
        renamed = renamed || next != rel;
        rel = next;
    };
    move(m_project.globalScript);
    move(m_project.boardFile);
    for (Resource &r : m_project.resources) move(r.source);
    m_project.moveTo(QFileInfo(projectPath).absoluteFilePath());
    if (renamed) m_project.undo()->clear();           // its steps hold the old paths

    if (m_explorer) m_explorer->unwatch();
    m_draft.reset();
    if (!saveProject()) return false;
    m_explorer->setCurrentScreen(m_screen);
    updateTitle();
    updateStatus();
    addRecent(projectPath);
    return true;
}

// A project that you drop on the window opens, as it does from the Open dialog.
void MainWindow::dragEnterEvent(QDragEnterEvent *e)
{
    for (const QUrl &u : e->mimeData()->urls())
        if (u.isLocalFile() && isProjectPath(u.toLocalFile())) {
            e->acceptProposedAction();
            return;
        }
}

void MainWindow::dropEvent(QDropEvent *e)
{
    for (const QUrl &u : e->mimeData()->urls()) {
        if (!u.isLocalFile()) continue;
        const QString path = u.toLocalFile();
        if (!isProjectPath(path)) continue;
        e->acceptProposedAction();
        QTimer::singleShot(0, this, [this, path] {          // out of the drop, which holds the other program until it returns
            if (confirmLeave()) openFile(path);
        });
        return;
    }
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (!confirmLeave()) { e->ignore(); return; }
    saveLayout();
    e->accept();
}

// ------------------------------------------------------------------- editing

Node *MainWindow::targetContainer() const
{
    Node *n = m_session.selected();
    while (n && n != m_doc->root()) {
        const TagDef *def = Schema::find(n->tag);
        if (def && def->container) return n;
        n = n->parent;
    }
    return m_doc->root();
}

void MainWindow::addElement(const QString &tag)
{
    if (!Targets::tagAllowed(m_project.target, tag)) {
        statusBar()->showMessage(Targets::whyTagOff(m_project.target, tag), 5000);
        return;
    }
    Node *parent = targetContainer();
    const int n = int(parent->children.size());
    Node *e = Edit::add(m_doc, parent, tag, QPoint(8 + (n % 8) * 12, 8 + (n % 8) * 12));
    if (e) m_session.select(e);
}

QList<Node *> MainWindow::selectionRoots() const
{
    QList<Node *> set = m_session.selection();
    set.removeAll(m_doc->root());
    QList<Node *> out;
    for (Node *n : set) {
        bool inside = false;
        for (Node *o : set) inside = inside || (o != n && o->contains(n));
        if (!inside) out << n;
    }
    // The order of the document, so that a paste keeps the order that the elements had.
    QHash<const Node *, int> order;
    std::function<void(const Node *)> walk = [&](const Node *k) { order.insert(k, order.size()); for (const Node *c : k->children) walk(c); };
    walk(m_doc->root());
    std::sort(out.begin(), out.end(), [&](Node *a, Node *b) { return order.value(a) < order.value(b); });
    return out;
}

// One element is on the clipboard as itself. Several are in an `mui` element, so that the text is a document that the runtime reads.
void MainWindow::copy(bool cut)
{
    const QList<Node *> set = selectionRoots();
    if (set.isEmpty()) return;
    QString text;
    if (set.size() == 1) {
        text = XmlIO::writeFragment(set[0]);
    } else {
        text = QStringLiteral("<mui>\n");
        for (const Node *n : set) text += XmlIO::writeFragment(n, 1);
        text += QStringLiteral("</mui>\n");
    }
    QApplication::clipboard()->setText(text);
    m_pasteCount = 0;
    if (cut) deleteSelected();
}

void MainWindow::paste()
{
    XmlResult r = XmlIO::parse(QApplication::clipboard()->text());
    const bool wrapper = r.ok() && r.root->tag == QLatin1String("mui");
    if (!r.ok() || (!wrapper && !Schema::find(r.root->tag))) return;
    // A wrapper from a copy of several elements: its children are what to paste.
    QList<Node *> parts;
    if (wrapper) {
        for (Node *c : r.root->children)
            if (c->isElement() && Schema::find(c->tag)) parts << c;
    } else {
        parts << r.root.get();
    }
    if (parts.isEmpty()) return;
    QSet<QString> ids;
    collectIds(m_doc->root(), ids);
    ++m_pasteCount;
    Node *parent = targetContainer();
    QList<Node *> made;
    if (parts.size() > 1) m_doc->undo()->beginMacro(tr("Paste %1 elements").arg(parts.size()));
    for (Node *part : parts) {
        Node *n = wrapper ? part->clone() : r.root.release();
        uniquify(n, ids);
        for (const char *k : { "x", "y" }) {
            bool ok = false;
            const int v = n->attr(k).toInt(&ok);
            if (ok) m_doc->setAttr(n, k, QString::number(v + 8 * m_pasteCount));
        }
        m_doc->undo()->push(new InsertCommand(m_doc, parent, int(parent->children.size()), n, tr("Paste %1").arg(n->tag)));
        made << n;
    }
    if (parts.size() > 1) m_doc->undo()->endMacro();
    m_session.setSelection(made);
}

void MainWindow::deleteSelected()
{
    QList<Node *> set = m_session.selection();
    set.removeAll(m_doc->root());
    if (set.isEmpty()) return;
    Node *next = set.first()->parent;
    Edit::remove(m_doc, set);
    m_session.select(next);
}

void MainWindow::selectAll(bool wholeScreen)
{
    Node *primary = m_session.selected();
    QList<Node *> set;
    if (wholeScreen || !primary || primary == m_doc->root()) {
        std::function<void(Node *)> walk = [&](Node *n) {
            for (Node *c : n->children)
                if (c->isElement()) { set << c; walk(c); }
        };
        walk(m_doc->root());
        // A selection of the whole screen keeps the primary where it was.
    } else if (primary->parent) {
        for (Node *c : primary->parent->children)
            if (c->isElement()) set << c;
    }
    if (set.isEmpty()) return;
    if (primary && set.removeAll(primary)) set.prepend(primary);
    m_session.setSelection(set);
}

void MainWindow::duplicateSelected()
{
    const QList<Node *> set = selectionRoots();
    if (set.isEmpty()) return;
    QList<Node *> copies;
    if (set.size() > 1) m_doc->undo()->beginMacro(tr("Duplicate %1 elements").arg(set.size()));
    for (Node *n : set)
        if (Node *c = Edit::duplicate(m_doc, n)) copies << c;
    if (set.size() > 1) m_doc->undo()->endMacro();
    if (!copies.isEmpty()) m_session.setSelection(copies);
}

void MainWindow::restack(bool toFront)
{
    QList<Node *> set = m_session.selection();
    set.removeAll(m_doc->root());
    // Move them one after the other, so that they keep their order between them: the front-most last to the front, or the back-most
    // last to the back.
    std::sort(set.begin(), set.end(), [&](Node *a, Node *b) { return toFront ? a->indexInParent() < b->indexInParent() : a->indexInParent() > b->indexInParent(); });
    if (set.isEmpty()) return;
    if (set.size() > 1) m_doc->undo()->beginMacro(toFront ? tr("Bring to front") : tr("Send to back"));
    for (Node *n : set)
        if (n->parent) Edit::move(m_doc, n, n->parent, toFront ? int(n->parent->children.size()) - 1 : 0);
    if (set.size() > 1) m_doc->undo()->endMacro();
}

void MainWindow::restackStep(int direction)
{
    QList<Node *> set = m_session.selection();
    set.removeAll(m_doc->root());
    Edit::restackStep(m_doc, set, direction);
}


// ---------------------------------------------------------------------- view

void MainWindow::zoomBy(int direction)
{
    int idx = 0;
    for (int i = 0; i < int(std::size(kZoomLevels)); ++i)
        if (kZoomLevels[i] <= m_canvas->zoom()) idx = i;
    idx = qBound(0, idx + direction, int(std::size(kZoomLevels)) - 1);
    m_canvas->setZoom(kZoomLevels[idx]);
}

void MainWindow::fit() { m_canvas->setZoom(m_canvas->fitZoom(m_scroll->viewport()->size())); }

// ------------------------------------------------------------ command palette

void MainWindow::showPalette()
{
    struct Entry { QAction *action; QString name; };
    QList<Entry> entries;
    std::function<void(QMenu *, const QString &)> walk = [&](QMenu *menu, const QString &path) {
        for (QAction *a : menu->actions()) {
            if (a->isSeparator()) continue;
            const QString name = a->text().remove('&').remove(u'…');
            if (a->menu()) walk(a->menu(), path + name + ": ");
            else if (!name.isEmpty()) entries.append({ a, path + name });
        }
    };
    for (QAction *top : menus()->actions())
        if (top->menu()) walk(top->menu(), QString());

    auto *frame = new QFrame(this, Qt::Popup);
    frame->setObjectName("palette");
    frame->setAttribute(Qt::WA_DeleteOnClose);
    auto *l = new QVBoxLayout(frame);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(0);
    auto *edit = new QLineEdit;
    edit->setPlaceholderText(tr("Type a command"));
    auto *list = new QListWidget;
    list->setFrameShape(QFrame::NoFrame);
    list->setFocusPolicy(Qt::NoFocus);
    l->addWidget(edit);
    l->addWidget(list);
    frame->resize(480, 300);
    frame->move(mapToGlobal(QPoint((width() - frame->width()) / 2, 56)));

    auto fill = [=](const QString &filter) {
        list->clear();
        const QStringList words = filter.toLower().split(' ', Qt::SkipEmptyParts);
        for (const Entry &e : entries) {
            bool all = true;
            for (const QString &w : words) all = all && e.name.toLower().contains(w);
            if (!all) continue;
            const QString key = e.action->shortcut().toString(QKeySequence::NativeText);
            auto *item = new QListWidgetItem(key.isEmpty() ? e.name : e.name + "    " + key);
            item->setData(Qt::UserRole, QVariant::fromValue(reinterpret_cast<quintptr>(e.action)));
            item->setFlags(e.action->isEnabled() ? item->flags() : Qt::NoItemFlags);
            list->addItem(item);
        }
        if (list->count()) list->setCurrentRow(0);
    };
    fill({});
    connect(edit, &QLineEdit::textChanged, frame, fill);
    auto run = [=] {
        if (auto *it = list->currentItem()) {
            auto *a = reinterpret_cast<QAction *>(it->data(Qt::UserRole).value<quintptr>());
            frame->close();
            QTimer::singleShot(0, a, &QAction::trigger);
        }
    };
    connect(edit, &QLineEdit::returnPressed, frame, run);
    connect(list, &QListWidget::itemClicked, frame, run);
    struct Nav : QObject {
        QListWidget *list;
        bool eventFilter(QObject *, QEvent *e) override {
            if (e->type() != QEvent::KeyPress) return false;
            const int k = static_cast<QKeyEvent *>(e)->key();
            if (k == Qt::Key_Down) list->setCurrentRow(qMin(list->currentRow() + 1, list->count() - 1));
            else if (k == Qt::Key_Up) list->setCurrentRow(qMax(list->currentRow() - 1, 0));
            else return false;
            return true;
        }
    };
    auto *nav = new Nav;
    nav->list = list;
    nav->setParent(frame);
    edit->installEventFilter(nav);
    frame->show();
    edit->setFocus();
}

void MainWindow::showAbout()
{
    QMessageBox box(this);
    box.setWindowTitle(tr("About mUI Studio"));
    box.setIconPixmap(AppIcon::icon().pixmap(64, 64));
    box.setText(
                       tr("<b>mUI Studio</b><br>A visual editor for mUI user interfaces.<br><br>"
                          "The design surface draws with the same library that runs on your device.") +
                    tr("<br><br>Version %1. Copyright Tanner Hollis.<br>"
                       "mUI Studio is free software under the GNU General Public License, version 3 only, with no warranty. "
                       "The code that it writes into your project is under the Apache License 2.0.<br><br>"
                       "Uses Qt %2 under the GNU Lesser General Public License, version 3, %3.<br>"
                       "Draws with mUI, under the Apache License 2.0.<br><br>Help > Licenses and Source Code has the texts, "
                       "and where to get the source.")
                        .arg(QStringLiteral(STUDIO_VERSION), QString::fromLatin1(qVersion()),
                             QLibraryInfo::isSharedBuild()
                                 ? tr("linked dynamically, so you can replace the Qt libraries")
                                 : tr("built into this program. The source code of Studio and of Qt, and how to build with your own Qt, are in the licenses")));
    box.exec();
}

// The notices and license texts, which are inside the program.
void MainWindow::showLicenses()
{
    QDialog d(this);
    d.setWindowTitle(tr("Licenses and Source Code"));
    d.resize(900, 600);
    auto *layout = new QVBoxLayout(&d);
    auto *split = new QSplitter(&d);
    auto *list = new QListWidget(split);
    auto *view = new QPlainTextEdit(split);
    view->setReadOnly(true);
    view->setLineWrapMode(QPlainTextEdit::NoWrap);
    view->setObjectName("licenseText");
    list->setObjectName("licenseList");
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    view->setFont(mono);
    const QList<Embedded::Document> docs = Embedded::legalDocuments();
    for (const Embedded::Document &doc : docs) list->addItem(doc.title);
    connect(list, &QListWidget::currentRowChanged, view, [view, docs](int row) {
        if (row >= 0 && row < docs.size()) view->setPlainText(Embedded::text(docs[row].path));
    });
    list->setCurrentRow(0);
    split->setStretchFactor(1, 1);
    split->setSizes({ 240, 660 });
    layout->addWidget(split);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &d);
    connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    layout->addWidget(buttons);
    d.exec();
}

// Saves a copy of the thermostat example where the user chooses, and opens it.
void MainWindow::openExample()
{
    if (!confirmLeave()) return;
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Save the Example In"), QSettings().value("dir").toString());
    if (dir.isEmpty()) return;
    QString err;
    const QString path = Embedded::saveExample(dir, &err);
    if (path.isEmpty()) {
        QMessageBox::warning(this, tr("Open Example"), err);
        return;
    }
    QSettings().setValue("dir", dir);
    openFile(path);
}

// ------------------------------------------------------------------- projects

void MainWindow::syncDeviceFromProject()
{
    if (!m_project.isOpen()) return;
    const DisplayConfig &d = m_project.display;
    for (Document *doc : m_docs) doc->setDevice({ d.width, d.height, d.format });
}

bool MainWindow::maybeSaveProject()
{
    m_project.collect();
    if (!hasUnsavedChanges()) return true;
    const auto r = QMessageBox::question(this, tr("mUI Studio"), tr("Save changes to the project %1?").arg(m_project.name()),
                                         QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (r == QMessageBox::Cancel) return false;
    return r == QMessageBox::Discard || saveProject();
}

bool MainWindow::saveProject()
{
    if (!saveSharedScripts()) return false;
    QString err;
    if (!m_project.save(&err)) {
        QMessageBox::warning(this, tr("Save Project"), tr("Couldn't save the project.\n\n%1").arg(err));
        return false;
    }
    for (Document *d : std::as_const(m_docs)) d->markSaved();
    updateTitle();
    return true;
}

bool MainWindow::openProjectFile(const QString &path)
{
    QString err;
    m_replacing = true;
    if (!m_project.load(path, &err)) {
        m_replacing = false;
        QMessageBox::warning(this, tr("Open Project"), tr("Couldn't open %1.\n\n%2").arg(path, err));
        return false;
    }
    if (m_explorer) m_explorer->unwatch();
    m_draft.reset();
    QSettings().setValue("dir", QFileInfo(path).absolutePath());
    addRecent(path);
    showProject();
    // A project file that you edited by hand can have a name that the exporter refuses, such as a resource called
    // "my-font". Say so now, in Build Output, and not when the export stops.
    const QStringList problems = m_project.validate();
    if (!problems.isEmpty()) {
        ExportReport report;
        report.log << tr("The project file has problems that stop the export:");
        report.errors = problems;
        m_buildPanel->showReport(report);
        m_buildDock->show();
        statusBar()->showMessage(tr("The project has %n problem(s). See Build Output.", nullptr, int(problems.size())), 8000);
    }
    return true;
}

void MainWindow::projectProperties(int page)
{
    m_project.collect();
    ProjectPropertiesDialog dlg(&m_project, page, this);
    if (dlg.exec() == QDialog::Accepted) QTimer::singleShot(0, this, [this] { fit(); });
}

void MainWindow::openScreen(const QString &relative)
{
    const int existing = tabFor(relative);
    if (existing >= 0) {
        m_tabs->setCurrentIndex(existing);           // switchTo() does the rest
        return;
    }
    if (!m_project.has(relative)) return;
    Document *d = m_docs.value(relative);          // a closed tab keeps its document
    if (!d) {
        d = loadDocument(relative);
        if (!d) return;
        adopt(relative, d);
    }
    m_switching = true;
    const int i = m_tabs->addTab(relative);
    m_tabs->setTabData(i, relative);
    m_tabs->setCurrentIndex(tabFor(relative));
    m_switching = false;
    showDoc(relative);
    m_center->setCurrentWidget(m_scroll);
    syncDeviceFromProject();
    m_explorer->setCurrentScreen(relative);
    updateTitle();
    updateStatus();
    QTimer::singleShot(150, this, [this] { fit(); });
}

void MainWindow::newScreen()
{
    bool ok = false;
    QString name = QInputDialog::getText(this, tr("Add New Screen"), tr("Screen name"), QLineEdit::Normal, tr("settings"), &ok).trimmed();
    if (!ok || name.isEmpty()) return;
    if (!checkScreenName(name, tr("Add New Screen"))) return;
    m_project.edit(tr("Add screen"), [&](Project &p) {
        p.screens << name;
        p.screenText.insert(name, Project::blankScreen());
    });
    openScreen(name);
}

void MainWindow::newTemplate()
{
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Add New Template"), tr("Template name"), QLineEdit::Normal, tr("Row"), &ok).trimmed();
    if (!ok || name.isEmpty()) return;
    const QString problem = m_project.templateNameProblem(name);
    if (!problem.isEmpty()) {
        QMessageBox::warning(this, tr("Add New Template"), problem);
        return;
    }
    const QString key = Project::templateKey(name);
    m_project.edit(tr("Add template"), [&](Project &p) {
        p.templates << key;
        p.screenText.insert(key, Project::blankTemplate());
    });
    openScreen(key);
}

void MainWindow::addResource()
{
    if (m_project.memories.isEmpty()) {
        QMessageBox::information(this, tr("Add Resource"), tr("Add a memory in Project Properties first. Resources are placed in a memory."));
        projectProperties(1);
        return;
    }
    const QStringList files = QFileDialog::getOpenFileNames(this, tr("Add Resource"), m_project.dir(),
                                                            tr("All files (*);;Fonts and images (*.ttf *.otf *.png)"));
    for (const QString &f : files) {
        Resource r;
        r.source = m_project.relativeTo(f);
        ResourceDialog dlg(&m_project, r, true, this);
        if (dlg.exec() != QDialog::Accepted) break;
        if (!storeResource(dlg.resource(), QString())) break;
    }
}

void MainWindow::editResource(const QString &name)
{
    Resource *r = m_project.resource(name);
    if (!r) return;
    ResourceDialog dlg(&m_project, *r, false, this);
    if (dlg.exec() != QDialog::Accepted) return;
    storeResource(dlg.resource(), name);
}

void MainWindow::configureAsset(const QString &relative)
{
    if (m_project.memories.isEmpty()) {
        addResource();                              // says why, and opens the settings
        return;
    }
    Resource r;
    r.source = relative;
    ResourceDialog dlg(&m_project, r, true, this);
    if (dlg.exec() == QDialog::Accepted) storeResource(dlg.resource(), QString());
}

bool MainWindow::storeResource(Resource r, const QString &replaces)
{
    const Resource *old = replaces.isEmpty() ? nullptr : m_project.resource(replaces);
    if (!old || old->source != r.source) {
        QString error;
        const QString copied = m_project.importAsset(r.source, &error);
        if (copied.isEmpty()) {
            QMessageBox::warning(this, tr("Add Resource"), error);
            return false;
        }
        r.source = copied;
    }
    if (replaces.isEmpty()) m_project.edit(tr("Add resource"), [&](Project &p) { p.resources << r; });
    else m_project.edit(tr("Change resource"), [&](Project &p) { if (Resource *x = p.resource(replaces)) *x = r; });
    return true;
}

void MainWindow::buildResources()
{
    if (!requireSaved()) return;
    m_project.collect();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const ExportReport rep = Exporter::run(m_project);
    QApplication::restoreOverrideCursor();
    m_buildPanel->showReport(rep);
    m_buildDock->show();
    statusBar()->showMessage(rep.ok ? tr("Build succeeded") : tr("Build failed"), 6000);
}

void MainWindow::buildBundle()
{
    if (!requireSaved()) return;
    m_project.collect();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const BundleReport rep = BundleBuilder::run(m_project);
    QApplication::restoreOverrideCursor();
    m_buildPanel->showBundleReport(rep);
    m_buildDock->show();
    statusBar()->showMessage(rep.ok ? tr("Bundle built") : tr("Build failed"), 6000);
}

void MainWindow::testBoardEvents()
{
    if (!requireSaved()) return;
    m_project.collect();
    EventTestDialog dialog(m_project, m_screen, this);
    dialog.exec();
}

void MainWindow::exportCCode()
{
    if (!requireSaved()) return;
    m_project.collect();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    StaticExportOptions options;
    const StaticExportReport rep = StaticExporter::run(m_project, options);
    QApplication::restoreOverrideCursor();
    m_buildPanel->showStaticReport(rep);
    m_buildDock->show();
    statusBar()->showMessage(rep.ok ? tr("C code exported") : tr("Export failed"), 6000);
}

void MainWindow::collapsePropertyGroups(const QStringList &names)
{
    m_props->collapseGroupsForThisRun(names);
}

void MainWindow::demoDrag(const QString &id, int dx, int dy)
{
    std::function<Node *(Node *)> walk = [&](Node *n) -> Node * {
        if (n->attr("id") == id) return n;
        for (Node *c : n->children)
            if (c->isElement())
                if (Node *f = walk(c)) return f;
        return nullptr;
    };
    m_canvas->demoDrag(walk(m_doc->root()), dx, dy);
}

void MainWindow::selectElement(const QString &id)
{
    std::function<Node *(Node *, const QString &)> walk = [&](Node *n, const QString &want) -> Node * {
        if (n->isElement() && n->attr(QStringLiteral("id")) == want) return n;
        for (Node *c : n->children)
            if (Node *hit = walk(c, want)) return hit;
        return nullptr;
    };
    // Several ids, separated by commas, select all of them. The first is the primary.
    QList<Node *> found;
    for (const QString &one : id.split(',', Qt::SkipEmptyParts))
        if (Node *n = walk(m_doc->root(), one.trimmed())) found << n;
    if (!found.isEmpty()) m_session.setSelection(found);
}

void MainWindow::showScript()
{
    const QList<Node *> scripts = scriptsOf(m_screen);
    if (!scripts.isEmpty()) openScriptTab(scripts.first());
    else openSharedTab(false);
}

void MainWindow::setZoomForPicture(int zoom) { m_canvas->setZoom(zoom); }

void MainWindow::showGridForPicture(int size)
{
    m_canvas->setGridSize(size);
    m_canvas->setGridShown(true);
}

void MainWindow::sharedScripts()
{
    openSharedTab(false);
}

// The script elements of a screen, after it is opened. Empty if it can't be.
QList<Node *> MainWindow::scriptsOf(const QString &screen)
{
    if (screen != m_screen) openScreen(screen);
    QList<Node *> out;
    if (screen != m_screen || !m_doc) return out;
    std::function<void(Node *)> walk = [&](Node *n) {
        if (n->isElement() && n->tag == QLatin1String("script")) out << n;
        for (Node *c : n->children) walk(c);
    };
    walk(m_doc->root());
    return out;
}

// After a script edit: the screen's undo history takes Undo, though the Project Explorer has the focus.
void MainWindow::scriptsChanged(const QString &screen, Node *show)
{
    m_undoGroup.setActiveStack(m_doc->undo());
    m_explorer->rebuild();
    pruneScriptTabs();
    updateTitle();
    if (!show) return;
    m_session.select(show);
    m_explorer->selectScript(screen, int(scriptsOf(screen).indexOf(show)));
}

void MainWindow::openScript(const QString &screen, int ordinal)
{
    Node *n = scriptsOf(screen).value(ordinal);
    if (!n) return;
    m_session.select(n);
    m_explorer->selectScript(screen, ordinal);
    openScriptTab(n);
}

void MainWindow::addScript(const QString &screen)
{
    const QList<Node *> scripts = scriptsOf(screen);
    if (screen != m_screen || !m_doc) return;
    QStringList used;
    for (const Node *n : scripts) used << n->attr(QStringLiteral("name"));
    int number = 1;
    while (used.contains(QStringLiteral("script%1").arg(number))) ++number;
    auto *n = new Node(QStringLiteral("script"));
    n->attrs.append({ "type", "muis", false });
    n->attrs.append({ "name", QStringLiteral("script%1").arg(number), false });
    n->cdata = true;
    m_doc->undo()->push(new InsertCommand(m_doc, m_doc->root(), int(m_doc->root()->children.size()), n, tr("Add script")));
    scriptsChanged(screen, n);
    openScriptTab(n);
}

void MainWindow::renameScript(const QString &screen, int ordinal, const QString &name)
{
    Node *n = scriptsOf(screen).value(ordinal);
    if (!n || n->attr(QStringLiteral("name")) == name) return;
    Edit::setAttr(m_doc, n, QStringLiteral("name"), name, tr("Rename script"));
    scriptsChanged(screen, n);
}

void MainWindow::removeScript(const QString &screen, int ordinal)
{
    Node *n = scriptsOf(screen).value(ordinal);
    if (!n) return;
    Edit::remove(m_doc, { n });
    scriptsChanged(screen, nullptr);
}

void MainWindow::moveScript(const QString &screen, int ordinal, int direction)
{
    const QList<Node *> scripts = scriptsOf(screen);
    Node *n = scripts.value(ordinal), *other = scripts.value(ordinal + direction);
    if (!n || !other || other->parent != n->parent) return;
    Edit::move(m_doc, n, n->parent, other->indexInParent());
    scriptsChanged(screen, n);
}
