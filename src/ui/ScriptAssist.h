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
    const ScriptIntel::Scope &scope() const { return m_scope; }

    bool listVisible() const;
    QStringList listedLabels() const;
    // The words in the list, with the one selected first.
    int currentRow() const;

    // Shows the list for the word at the cursor. With `force`, it also shows when no letter
    // has been typed yet, as for Ctrl+Space.
    void showCompletion(bool force);
    void hideList();
    // Puts the selected item in the text.
    bool accept();
    void move(int rows);
    void updateHint();
    QString hintText() const;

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
};
