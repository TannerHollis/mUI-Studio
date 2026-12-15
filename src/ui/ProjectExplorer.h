// The project tree: screens and resources. Double-click a screen to open it,
// or a resource to edit how it is baked.
#pragma once

#include <QTreeWidget>

#include "core/Project.h"

class ProjectExplorer : public QTreeWidget {
    Q_OBJECT
public:
    explicit ProjectExplorer(Project *project, QWidget *parent = nullptr);
    void rebuild();
    void setCurrentScreen(const QString &relative);

signals:
    void screenActivated(const QString &relative);
    void resourceActivated(const QString &name);
    void removeScreen(const QString &relative);
    void removeResource(const QString &name);
    void addScreen();
    void addResource();
    void properties();

protected:
    void contextMenuEvent(QContextMenuEvent *) override;

private:
    Project *m_project;
    QString m_current;
};
