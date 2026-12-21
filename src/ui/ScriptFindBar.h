// SPDX-License-Identifier: GPL-3.0-only
// The bar above the script editor for Find, Replace, and Go to line. Ctrl+F, Ctrl+H, and
// Ctrl+G in the editor show it, F3 and Shift+F3 find the next and previous match, and
// Esc hides it. Replacing goes through the editor's text, so Undo undoes it.
#pragma once

#include <QTextDocument>
#include <QWidget>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class ScriptEdit;

class ScriptFindBar : public QWidget {
    Q_OBJECT
public:
    enum class Mode { Find, Replace, GoToLine };

    explicit ScriptFindBar(ScriptEdit *editor, QWidget *parent = nullptr);

    void open(Mode mode);
    void findNext(bool backward = false);
    // Replaces the match at the cursor, if there is one, and moves to the next. Returns true if it replaced.
    bool replaceOne();
    // Replaces every match, as one undo step. Returns how many.
    int replaceAll();
    int matchCount() const;


    QLineEdit *findField() const { return m_find; }
    QLineEdit *replaceField() const { return m_replace; }
    QSpinBox *lineField() const { return m_line; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QTextDocument::FindFlags flags(bool backward) const;
    void updateCount();
    void showRows(Mode mode);

    ScriptEdit *m_edit;
    QLineEdit *m_find, *m_replace;
    QSpinBox *m_line;
    QCheckBox *m_case, *m_word;
    QLabel *m_count;
    QWidget *m_findRow, *m_replaceRow, *m_lineRow;
};
