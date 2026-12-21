// SPDX-License-Identifier: GPL-3.0-only
// The list of elements that you can add. Drag one onto the design surface, or
// double-click it to add it to the selected container.
#pragma once

#include <QTreeWidget>

class Project;

class Toolbox : public QTreeWidget {
    Q_OBJECT
public:
    explicit Toolbox(QWidget *parent = nullptr);
    void rebuild();                         // after a theme change
    // Turns off the elements that the project's target leaves out. The tooltip says why. Call it again when the target changes.
    void setProject(const Project *project);

signals:
    void activated(const QString &tag);

private:
    const Project *m_project = nullptr;

protected:
    QMimeData *mimeData(const QList<QTreeWidgetItem *> &items) const override;
};
