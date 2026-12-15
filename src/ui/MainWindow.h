#pragma once

#include <QComboBox>
#include <QHash>
#include <QLabel>
#include <QMainWindow>
#include <QTabBar>

#include "core/Document.h"
#include "core/Project.h"
#include "ui/Session.h"

class DesignCanvas;
class Toolbox;
class Outline;
class PropertyGrid;
class ProjectExplorer;
class BuildPanel;
class QDockWidget;
class QScrollArea;
class QMenu;
class QToolBar;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();
    bool openFile(const QString &path);
    bool openProjectFile(const QString &path);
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
    void resetTabs(const QString &key);     // closes every tab, and opens one for `key` unless it is empty
    int tabFor(const QString &key) const;
    void clearTabs();
    void stashShown();                      // remembers the shown screen's unsaved edits
    bool loadShown(const QString &key);     // shows a screen, with its unsaved edits if it has some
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
    void openScreen(const QString &relative);
    void addResource();
    void editResource(const QString &name);

    void syncDeviceFromProject();
    void updateProjectActions();
    void zoomBy(int direction);
    void fit();
    Node *targetContainer() const;

    Document m_doc;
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
    QString m_screen;                       // the open screen, relative to the project
    QTabBar *m_tabs = nullptr;              // one tab for each open screen. The tab's data is the screen's path.
    // The screens that are open but not shown. A screen with unsaved edits keeps them here as XML.
    struct Cached { QString xml; bool dirty = false; };
    QHash<QString, Cached> m_cache;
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
