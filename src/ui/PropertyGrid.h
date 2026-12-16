// Edits the properties of the selected element, grouped by category. A value
// you have set shows in bold; a value that comes from the style shows dim.
#pragma once

#include <QLabel>
#include <QTreeWidget>
#include <QWidget>
#include <functional>

#include "core/Schema.h"
#include "core/Session.h"

// Create it and use it from the GUI thread only. Every edit is an undo step on the document.
class PropertyGrid : public QWidget {
    Q_OBJECT
public:
    // Shows the properties of the element that `session` has selected, and follows its selection and its edits.
    explicit PropertyGrid(Session *session, QWidget *parent = nullptr);

protected:
    void changeEvent(QEvent *e) override;

private:
    struct Row {
        PropDef def;
        QTreeWidgetItem *item = nullptr;
        QWidget *editor = nullptr;
        std::function<void()> refresh;      // reads the value from the node
    };

    void rebuild();
    void refreshValues();
    void write(const PropDef &def, const std::optional<QString> &value);
    void addRow(QTreeWidgetItem *category, const PropDef &def);
    QWidget *makeEditor(Row &row);
    void showHelp(const PropDef *def);
    bool isSet(const PropDef &def) const;
    QStringList classNames() const;
    QString current(const PropDef &def) const;

    Session *m_session;
    QLabel *m_title;
    QLabel *m_help;
    QTreeWidget *m_tree;
    QList<Row> m_rows;
    bool m_updating = false;
};
