// SPDX-License-Identifier: GPL-3.0-only
// Edits the properties of the selected element, grouped by category. A value
// you have set shows in bold; a value that comes from the style shows dim.
#pragma once

#include <QLabel>
#include <QSet>
#include <QToolButton>
#include <QTreeWidget>
#include <QLineEdit>
#include <QWidget>
#include <functional>

#include "core/Schema.h"
#include "core/Session.h"

// Create it and use it from the GUI thread only. Every edit is an undo step on the document.
class PropertyGrid : public QWidget {
    Q_OBJECT
    friend class WindowTest;            // tests/window reads what the panel holds
public:
    // Shows the properties of the element that `session` has selected, and follows its selection and its edits.
    explicit PropertyGrid(Session *session, QWidget *parent = nullptr);

    // Closes these groups for this run only. The settings stay as they are. It is for pictures.
    void collapseGroupsForThisRun(const QStringList &names);

protected:
    void changeEvent(QEvent *e) override;
    void applyTreeStyle();
    bool eventFilter(QObject *watched, QEvent *e) override;

private:
    struct Row {
        PropDef def;
        QTreeWidgetItem *item = nullptr;
        QWidget *editor = nullptr;
        QToolButton *reset = nullptr;       // takes the value out of the file, so the default applies again
        std::function<void()> refresh;      // reads the value from the node
    };

    void rebuild();
    void selectionChanged();
    void groupToggled(QTreeWidgetItem *item);
    void updateHeader(QTreeWidgetItem *category);
    void setAllGroups(bool open);
    static QStringList collapsedGroups();
    static QList<QWidget *> focusParts(QWidget *editor);
    void refreshValues();
    // Shows the rows whose label or attribute name has the text of the search box, and the groups that have such a row.
    void applyFilter();
    QString headerText(const Node *n) const;
    void write(const PropDef &def, const std::optional<QString> &value);
    void addRow(QTreeWidgetItem *category, const PropDef &def);
    QWidget *makeEditor(Row &row);
    void showHelp(const PropDef *def);
    bool isSet(const PropDef &def) const;
    // What the runtime does to the value in the file: a number it limits, or a size that shows nothing. Empty if nothing.
    QString limitNote(const PropDef &def) const;
    QStringList classNames() const;
    QString current(const PropDef &def) const;
    // For a set of elements: true when they don't all have the same value for this row.
    bool isMixed(const PropDef &def) const;
    // Blanks the editor of a row whose value differs between the selected elements, with "(mixed)" as its placeholder, so that the box
    // doesn't look as if the values were the same. Typing a value applies it to all of them. Undoes that when they are the same.
    void showMixed(Row &row, bool mixed);
    // The tags that the selection is made of, which decide the rows. One for a single element.
    QString shapeOfSelection() const;

    Session *m_session;
    QLabel *m_title;
    QLineEdit *m_search;
    QLabel *m_help;
    QTreeWidget *m_tree;
    QList<Row> m_rows;
    bool m_updating = false;
    QStringList m_alsoInFile;           // the attributes that the panel hides and the file still has
    void removeAlsoInFile();            // takes them out of the file, as one undo step
    void resetRow(const PropDef &def);
    QString m_shape;                    // the tag and the parent tag that the rows are for
    QSet<QString> m_collapsed;          // the names of the groups that are closed, kept in the settings
};
