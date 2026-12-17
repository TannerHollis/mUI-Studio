// The completion list and the signature hint of the script editor. They are views of
// core/ScriptIntel: this class asks it what to offer, and ScriptEdit tells this class
// about the keys.
#pragma once

#include <QFrame>

#include "core/ScriptIntel.h"

class QLabel;
class QListWidget;
class ScriptEdit;

class ScriptAssist : public QObject {
    Q_OBJECT
public:
    explicit ScriptAssist(ScriptEdit *editor);

    void setScope(const ScriptIntel::Scope &scope) { m_scope = scope; }
    // For a script of the typed language. It completes and hints from the typed language and the names of the scope.
    void setTyped(bool typed) { if (typed != m_typed) { m_typed = typed; hideAll(); } }
    const ScriptIntel::Scope &scope() const { return m_scope; }

    bool listVisible() const;
    QStringList listedLabels() const;
    // The row that is selected, from 0.
    int currentRow() const;

    // Shows the list for the word at the cursor. With `force`, it also shows when no letter
    // has been typed yet, as for Ctrl+Space.
    void showCompletion(bool force);
    // Hides the list.
    void hideList();
    // Hides the list and the hint.
    void hideAll();
    // Puts the selected item in the text.
    // Returns true if there was an item to put.
    bool accept();
    // Selects the row that is `rows` below the selected one, or above it if `rows` is negative.
    void move(int rows);
    // Shows or hides the signature hint for the call that the cursor is in.
    void updateHint();
    // The text of the hint, or an empty string if it is hidden.
    QString hintText() const;

    // For tests: where the list is, which row is at its top, its viewport, the middle of a row in it, and its style.
    QRect listGeometry() const;
    int firstVisibleRow() const;
    QWidget *rowsViewport() const;
    QPoint rowCenter(int row) const;
    QString listStyle() const;

    // Passes a key to the list. Returns true if the list used it.
    bool handleKey(QKeyEvent *event);

private:
    void place(QWidget *widget, bool above);
    void showDoc();

    ScriptEdit *m_edit;
    ScriptIntel::Scope m_scope;
    QList<ScriptIntel::Item> m_items;
    QFrame *m_list;
    QListWidget *m_rows;
    QLabel *m_doc;
    QLabel *m_hint;
    bool m_typed = false;
};
