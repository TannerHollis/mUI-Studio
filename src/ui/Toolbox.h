// The list of elements that you can add. Drag one onto the design surface, or
// double-click it to add it to the selected container.
#pragma once

#include <QTreeWidget>

class Toolbox : public QTreeWidget {
    Q_OBJECT
public:
    explicit Toolbox(QWidget *parent = nullptr);
    void rebuild();                         // after a theme change

signals:
    void activated(const QString &tag);

protected:
    QMimeData *mimeData(const QList<QTreeWidgetItem *> &items) const override;
};
