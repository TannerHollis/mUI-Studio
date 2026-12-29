// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QComboBox>
#include <QHash>
#include <QLabel>
#include <QMainWindow>
#include <QTemporaryDir>
#include <memory>
#include <QTabBar>
#include <QUndoGroup>

#include "core/Arrange.h"
#include "core/Document.h"
#include "core/Project.h"
#include "core/Session.h"
#include "ui/TitleBar.h"

class DesignCanvas;
class Toolbox;
class Outline;
class PropertyGrid;
class ProjectExplorer;
class BuildPanel;
class ScriptPanel;
class SharedScriptPage;
class QStackedWidget;
class StylePanel;
class QDockWidget;
class QScrollArea;
class QMenu;
class QToolBar;

// The main window of Studio: the menus, the docks, and one tab for each open screen.
//
// Create it in the GUI thread after the `QApplication`. The `open...` and `show...` functions below are what the
// command line calls, and the others are what the menus call. Each one acts on the screen that is shown.
class MainWindow : public chrome::Window {
    Q_OBJECT
    friend class WindowTest;               // tests/window reads what the window holds
public:
    MainWindow();
    // The undo stacks go before the actions do. Stop their last signals from reaching a window that is half gone.
    ~MainWindow() override { m_undoGroup.disconnect(this); m_session.disconnect(this); m_project.disconnect(this); }
    // Opens a screen of the project in a tab, or shows its tab if it is open. Returns false and tells the user if it can't read it.
    // Opens a project (`.muiproj`).
    bool openFile(const QString &path);
    // The filters of the Open dialog: projects first, which is the default, then screens, then every file.
    static QString openFilter();
    // The filter of the dialogs that make or open a project.
    static QString projectFilter();
    // The projects that you opened last, newest first, at most `kRecentMax`. They are saved in the settings.
    static QStringList recentProjects();
    static constexpr int kRecentMax = 10;
    // Puts a project at the top of the list.
    void addRecent(const QString &path);
    void clearRecent();
    // Opens a project from the list. If the file is gone, says so, takes it off the list, and returns false.
    bool openRecent(const QString &path);
    // `path` with `.muiproj` on the end unless it has it.
    static QString withProjectSuffix(const QString &path);
    // Makes the shown screen, which isn't in a project, the first screen of a new project in `projectPath`. A screen with a file
    // keeps it, and a new one is saved next to the project as `main`. Returns false, and says why, if it can't.
    bool saveProjectTo(const QString &projectPath);
    // Opens a `.muiproj` file, and its screens. Returns false and tells the user if it can't read it.
    bool openProjectFile(const QString &path);
    void openScreen(const QString &relative);        // opens a screen of the project in its own tab
    void selectElement(const QString &id);
    bool runCommand(const QString &text);            // for pictures: triggers the enabled command with this text
    QDialog *targetDialog(const QString &preset);   // Project Properties on its Target tab, for a picture. The caller deletes it.
    QDialog *stepDialog();                           // the Step and Repeat box. The caller runs it and deletes it.
    void stepAndRepeatForPicture(int count, int dx, int dy) { stepAndRepeat(count, dx, dy); }
    // Closes these property groups for this run only, for pictures.
    void collapsePropertyGroups(const QStringList &names);           // selects the element with this id in the shown screen
    // For pictures: moves the element by `dx` and `dy` and holds the button down, and sets the zoom.
    void demoDrag(const QString &id, int dx, int dy);
    void setZoomForPicture(int zoom);
    void showGridForPicture(int size);                // without saving it
    void showScript();                                // shows the first script of the screen
    // Builds the fonts and images of the project into `.bin` files, and writes `assets.h` (F7).
    void buildResources();
    // Writes the C code of the project to the `c` folder of its output folder (F8).
    void exportCCode();
    void testBoardEvents();
    void buildBundle();
    // Writes the size of the window and the place of every pane to the settings. The window does it when it closes.
    void saveLayout();
    // Puts every pane back where it starts, and forgets the saved layout.
    void resetLayout();

protected:
    void closeEvent(QCloseEvent *) override;
    void dragEnterEvent(QDragEnterEvent *) override;
    void dropEvent(QDropEvent *) override;

private:
    void createActions();
    void createMenus();
    void createToolBar();
    void createDocks();
    void createStatusBar();
    void refreshIcons();
    void applyTheme(int mode);

    Document *adopt(const QString &key, Document *d);
    void showDoc(const QString &key);
    void release(Document *d);
    Document *loadDocument(const QString &name);
    void collectScreens();
    void reconcileScreens();
    void screenRenamed(const QString &from, const QString &to);
    bool checkScreenName(const QString &name, const QString &title);
    bool hasUnsavedChanges() const;
    // True while the documents don't belong to the project yet, so that nothing writes them into it.
    bool m_replacing = false;
    int tabFor(const QString &key) const;
    void switchTo(int index);
    void closeTab(int index);
    void showTab(int index);                          // shows what the tab holds
    void openScriptTab(Node *script);                 // opens the tab of a script of the screen on show, or shows it
    void openSharedTab(bool board);                   // the same for the global script or the board declarations
    void toggleScript();                              // switches between a screen and its script
    void pruneScriptTabs();                           // closes the tabs of scripts that are gone
    bool saveSharedScripts();                         // writes the shared files that changed
    QString tabLabel(int index) const;
    int firstScreenTab() const;
    void newProject();
    // True while the project has no folder that you chose.
    // Renames a screen, or says why not. It can be undone.
    bool renameScreen(const QString &from, const QString &to);
    // Adds a copy of a screen after it, opens it, and returns its name.
    QString duplicateScreen(const QString &name);
    bool isUntitled() const { return m_draft != nullptr; }
    void open();
    bool save();
    bool saveAs();
    void updateTitle();
    void updateStatus();

    void addElement(const QString &tag);
    void copy(bool cut);
    void paste();
    void deleteSelected();
    void duplicateSelected();
    // Selects the siblings of the primary element (`wholeScreen` false), or every element of the screen. The primary stays the primary.
    void selectAll(bool wholeScreen);
    // The selected elements that the clipboard commands use: not the root, and not one that is inside another selected element. They
    // are in the order of the document.
    QList<Node *> selectionRoots() const;
    int m_pasteCount = 0;       // pastes since the last copy: each one goes 8 pixels further
    // Spaces the selected free elements one after another with this gap between each pair, along the axis. One undo step.
    void setGapOfSelection(Arrange::Axis axis, int gap);
    // Copies the selection `count` times, each copy `dx` and `dy` further than the one before. One undo step. The copies are selected.
    void stepAndRepeat(int count, int dx, int dy);
    void restack(bool toFront);
    void restackStep(int direction);                 // one place forward (1) or back (-1) among the siblings
    // Runs `fn` on the rectangles of the selection and writes back what changed, as one undo step. `freeOnly` leaves out the
    // children of a row, column, or grid. `toParent` aligns a single element to its parent.
    void arrangeSelection(const QString &text, bool freeOnly, bool toParent,
                          const std::function<QList<QRect>(const QList<QRect> &, const QRect &)> &fn);
    // Each free element goes through `fn` with the rectangle of its own parent, so a selection in several parents works.
    void arrangeInParent(const QString &text, const std::function<QRect(const QRect &, const QRect &)> &fn);
    // Writes the rectangles in `after` for the elements in `set` that differ from `before`, as one undo step.
    void writeRects(const QString &text, const QList<Node *> &set, const QList<QRect> &before, const QList<QRect> &after);
    void updateArrangeActions();
    Arrange::LayoutKind layoutKindOfSelection() const;
    Node *layoutContainerOfSelection() const;
    bool arrangeInLayout(QAction *action);
    QAction *makeParent(const QString &text, const char *icon, const QKeySequence &key, const QString &tip,
                        const std::function<QRect(const QRect &, const QRect &)> &fn);
    int m_lastStepDx = 16, m_lastStepDy = 0;        // what the Step and Repeat box starts with
    QAction *makeArrange(const QString &text, const char *icon, const QKeySequence &key, const QString &tip,
                         const std::function<QList<QRect>(const QList<QRect> &, const QRect &)> &fn, bool freeOnly);
    void showPalette();
    void showAbout();
    void showLicenses();
    void openExample();
    void applyDefaultLayout();                  // puts every pane where it starts

    // Projects
    bool saveProject();
    bool maybeSaveProject();
    void projectProperties(int page = 0);
    void sharedScripts();
    // The scripts of a screen, counted from 0 in document order. Each one opens the screen first.
    void openScript(const QString &screen, int ordinal);
    void addScript(const QString &screen);
    void renameScript(const QString &screen, int ordinal, const QString &name);
    void removeScript(const QString &screen, int ordinal);
    void moveScript(const QString &screen, int ordinal, int direction);
    QList<Node *> scriptsOf(const QString &screen);
    void scriptsChanged(const QString &screen, Node *show);
    void newScreen();
    void newTemplate();

    void addResource();
    void editResource(const QString &name);
    void configureAsset(const QString &relative);
    // Puts a resource that the dialog made into the project. Its file is copied into `assets`, unless it is the file
    // that the resource `replaces` had already. An empty `replaces` adds the resource.
    bool storeResource(Resource r, const QString &replaces);

    void syncDeviceFromProject();
    void zoomBy(int direction);
    void fit();
    Node *targetContainer() const;

    QUndoGroup m_undoGroup;
    QHash<QString, Document *> m_docs;       // every open document, by screen path. Each one is a screen of the project.
    Document *m_doc = nullptr;                // the one that is shown
    Project m_project;
    // An untitled project lives in this folder until you save it. m_draftStart is what Studio put there.
    std::unique_ptr<QTemporaryDir> m_draft;
    QMap<QString, QByteArray> m_draftStart;
    void createUntitled();
    void showProject();
    QString addBlankScreen();
    QMap<QString, QByteArray> draftFiles() const;
    bool hasUntitledWork();
    bool confirmLeave();
    bool requireSaved();
    Session m_session;
    DesignCanvas *m_canvas = nullptr;
    QScrollArea *m_scroll = nullptr;
    Toolbox *m_toolbox = nullptr;
    Outline *m_outline = nullptr;
    PropertyGrid *m_props = nullptr;
    ProjectExplorer *m_explorer = nullptr;
    BuildPanel *m_buildPanel = nullptr;
    QDockWidget *m_buildDock = nullptr;
    ScriptPanel *m_scriptPanel = nullptr;                // a page of m_center, for the script of a tab
    SharedScriptPage *m_globalPage = nullptr, *m_boardPage = nullptr;     // pages of m_center, for the two shared files
    QStackedWidget *m_center = nullptr;      // the design surface, or the editor that the current tab asks for
    QDockWidget *m_styleDock = nullptr;
    StylePanel *m_stylePanel = nullptr;
    QString m_screen;                       // the open screen, relative to the project
    // One tab for each open screen, and for each open script. The data of a screen is its path. The data of a script is
    // "script|<path of its screen>|<uid of its node>", and of a shared file "shared|global" or "shared|board".
    QTabBar *m_tabs = nullptr;
    bool m_switching = false;
    QMenu *m_recentMenu = nullptr;
    void rebuildRecentMenu();
    QLabel *m_deviceLabel = nullptr;
    QLabel *m_selectionLabel = nullptr;
    QLabel *m_pointerLabel = nullptr;
    QLabel *m_problemLabel = nullptr;
    QComboBox *m_zoomBox = nullptr;
    QToolBar *m_toolbar = nullptr;
    QMenu *m_viewMenu = nullptr;

    QAction *aSelectAll = nullptr, *aSelectScreen = nullptr;
    QAction *aNew, *aOpen, *aSave, *aSaveAs, *aExit;
    QAction *aUndo, *aRedo, *aCut, *aCopy, *aPaste, *aDuplicate, *aDelete, *aFront, *aBack;
    QAction *aZoomIn, *aZoomOut, *aZoom100, *aFit, *aPalette, *aResetLayout, *aDevice, *aAbout, *aLicenses, *aExample;
    QList<QAction *> m_alignActions, m_distributeActions, m_sizeActions, m_parentActions, m_gapActions;
    QAction *aStepRepeat = nullptr;
    QAction *aGroup = nullptr, *aUngroup = nullptr;
    // Wraps the selected elements in a panel with no box, and takes them out again. See Arrange > Group.
    void groupSelection();
    void ungroupSelection();
    // Whether the selection can be grouped or ungrouped, and if not, the reason, for the tooltip.
    bool canGroup(QString *why) const;
    bool canUngroup(QString *why) const;
    QToolBar *m_arrangeBar = nullptr;
    QAction *aForward = nullptr, *aBackward = nullptr;
    QAction *aSnap = nullptr, *aGrid = nullptr, *aRulers = nullptr, *aClearGuides = nullptr;
    QList<QAction *> m_gridSizeActions;
    QAction *aThemeSystem, *aThemeDark, *aThemeLight, *aThemeMuiDark, *aThemeMuiLight;
    QAction *aProjectProps, *aTarget, *aSharedScripts, *aBoardScript, *aSwitchScript, *aNewScreen, *aAddResource, *aBuild, *aBundle, *aExportC, *aTestEvents;
};
