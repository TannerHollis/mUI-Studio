// SPDX-License-Identifier: GPL-3.0-only
// The project tree: the root script, the screens with their scripts, and the
// resources. Double-click a screen to open it, or a resource to edit how it is
// baked. Click a script of a screen to edit it.
//
// The root script is the project's global.muis. A screen's scripts are its
// <script> elements, and the ones with type="muis" share the scope of the screen.
#pragma once

class QFileSystemWatcher;
class QTimer;
#include <QTreeWidget>
#include <functional>

#include "core/Project.h"

class ProjectExplorer : public QTreeWidget {
    Q_OBJECT
public:
    explicit ProjectExplorer(Project *project, QWidget *parent = nullptr);
    void rebuild();
    void setCurrentScreen(const QString &relative);
    // Returns the open document of a screen, or nullptr. A screen that isn't open is read from its file.
    void setDocumentLookup(std::function<Document *(const QString &)> lookup) { m_document = std::move(lookup); }
    // Builds the tree again a moment later, after the scripts of a screen change.
    void queueRebuild();
    // Marks the row of a script, counting a screen's scripts from 0 in document order.
    void selectScript(const QString &screen, int ordinal);
    // The row of a screen, or nullptr.
    QTreeWidgetItem *screenItem(const QString &relative) const;

public:
    // Stops watching the folders of the project, so that they can be deleted. The next rebuild watches again.
    void unwatch();

signals:
    void screenActivated(const QString &relative);
    void resourceActivated(const QString &name);
    void askRenameScreen(const QString &name);
    void duplicateScreen(const QString &name);
    void removeScreen(const QString &relative);
    void removeResource(const QString &name);
    void configureAsset(const QString &relative);      // a file of `assets` that isn't a resource yet
    void addScreen();
    void addTemplate();
    void addResource();
    void properties();
    void rootScriptActivated(bool board);      // the global script, or the board declarations
    void scriptActivated(const QString &screen, int ordinal);
    void addScript(const QString &screen);
    void renameScript(const QString &screen, int ordinal, const QString &name);
    void removeScript(const QString &screen, int ordinal);
    void moveScript(const QString &screen, int ordinal, int direction);     // -1 up, 1 down

protected:
    void contextMenuEvent(QContextMenuEvent *) override;
    bool event(QEvent *) override;
    void keyPressEvent(QKeyEvent *) override;

private:
    void watch();
    QFileSystemWatcher *m_watcher = nullptr;
    QTimer *m_assetsChanged = nullptr;
    Project *m_project;
    QString m_current, m_scriptScreen;
    int m_scriptOrdinal = -1;
    bool m_building = false, m_queued = false;
    std::function<Document *(const QString &)> m_document;
};
