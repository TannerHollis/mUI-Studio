#pragma once

#include <QComboBox>
#include <QHash>
#include <QLabel>
#include <QMainWindow>
#include <QTabBar>
#include <QUndoGroup>

#include "core/Document.h"
#include "core/Project.h"
#include "core/Session.h"

class DesignCanvas;
class Toolbox;
class Outline;
class PropertyGrid;
class ProjectExplorer;
class BuildPanel;
class ScriptPanel;
class StylePanel;
class QDockWidget;
class QScrollArea;
class QMenu;
class QToolBar;

class MainWindow : public QMainWindow {
    Q_OBJECT
    friend class WindowTest;               // tests/window reads what the window holds
public:
    MainWindow();
    bool openFile(const QString &path);
    bool openProjectFile(const QString &path);
    void openScreen(const QString &relative);        // opens a screen of the project in its own tab
    void selectElement(const QString &id);           // selects the element with this id in the shown screen
    void showScript();                                // shows the script dock
    void buildResources();
    void exportCCode();

protected:
    void closeEvent(QCloseEvent *) override;

private:
    void createActions();
    void createMenus();
    void createToolBar();
    void createDocks();
    void createStatusBar();
    void refreshIcons();
    void applyTheme(int mode);

    bool maybeSave();
    bool maybeSaveAll();                    // the shown screen, and every other screen with unsaved edits
    Document *adopt(const QString &key, Document *d);
    void showDoc(const QString &key);
    void release(Document *d);
    Document *loadDocument(const QString &path);
    void replaceAll(Document *d);          // closes every document, and shows `d` instead
    int tabFor(const QString &key) const;
    void switchTo(int index);
    void closeTab(int index);
    void newDocument();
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
    void restack(bool toFront);
    void showDeviceDialog();
    void showPalette();
    void showAbout();

    // Projects
    void newProject();
    void openProject();
    bool saveProject();
    bool maybeSaveProject();
    void projectProperties(int page = 0);
    void newScreen();
    void addExistingScreen();

    void addResource();
    void editResource(const QString &name);

    void syncDeviceFromProject();
    void updateProjectActions();
    void zoomBy(int direction);
    void fit();
    Node *targetContainer() const;

    QUndoGroup m_undoGroup;
    QHash<QString, Document *> m_docs;       // every open document, by screen path. The key of a file that isn't a screen is empty.
    Document *m_doc = nullptr;                // the one that is shown
    Project m_project;
    Session m_session;
    DesignCanvas *m_canvas = nullptr;
    QScrollArea *m_scroll = nullptr;
    Toolbox *m_toolbox = nullptr;
    Outline *m_outline = nullptr;
    PropertyGrid *m_props = nullptr;
    ProjectExplorer *m_explorer = nullptr;
    BuildPanel *m_buildPanel = nullptr;
    QDockWidget *m_buildDock = nullptr;
    QDockWidget *m_scriptDock = nullptr;
    ScriptPanel *m_scriptPanel = nullptr;
    QDockWidget *m_styleDock = nullptr;
    StylePanel *m_stylePanel = nullptr;
    QString m_screen;                       // the open screen, relative to the project
    QTabBar *m_tabs = nullptr;              // one tab for each open screen. The tab's data is the screen's path.
    bool m_switching = false;
    QLabel *m_deviceLabel = nullptr;
    QLabel *m_selectionLabel = nullptr;
    QLabel *m_pointerLabel = nullptr;
    QLabel *m_problemLabel = nullptr;
    QComboBox *m_zoomBox = nullptr;
    QToolBar *m_toolbar = nullptr;
    QMenu *m_viewMenu = nullptr;

    QAction *aNew, *aOpen, *aSave, *aSaveAs, *aExit;
    QAction *aUndo, *aRedo, *aCut, *aCopy, *aPaste, *aDuplicate, *aDelete, *aFront, *aBack;
    QAction *aZoomIn, *aZoomOut, *aZoom100, *aFit, *aPalette, *aDevice, *aAbout;
    QAction *aThemeSystem, *aThemeDark, *aThemeLight;
    QAction *aNewProject, *aOpenProject, *aSaveProject, *aProjectProps, *aNewScreen, *aAddScreen, *aAddResource, *aBuild, *aExportC;
};
