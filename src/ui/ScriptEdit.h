// SPDX-License-Identifier: GPL-3.0-only
// A code editor for the text of a <script> element: line numbers, the current
// line, automatic indent, block indent, and brackets and quotes that close
// themselves. It takes its colors from ThemeManager.
//
// Adapted from CodeBlockTextEdit in the LogicElementsUI repository
// (src/dialogs/CodeBlockTextEdit.h and .cpp). The theme, the precompiled header,
// and the HDL-specific parts are replaced.
#pragma once

#include "core/ScriptCheck.h"
#include "core/ScriptIntel.h"

#include <QPlainTextEdit>
#include <functional>
#include <QSet>

class ScriptAssist;
class ScriptHighlighter;

// Create it and use it from the GUI thread only.
class ScriptEdit : public QPlainTextEdit {
    Q_OBJECT
public:
    explicit ScriptEdit(QWidget *parent = nullptr);

    // The comments that "Insert Starter Sections" in the context menu puts at the top of a script that has text.
    // Without a function, there is no such item.
    void setStarter(std::function<QString()> starter) { m_starter = std::move(starter); }
    // Puts the starter sections above the text, as comments. One undo step takes them away.
    void insertStarter();

    // Selects line `line`, counting from 1, and scrolls to it.
    void goToLine(int line);

    // Underlines the lines that have a problem. Hover over one to read it. They stay until you
    // call this again. An `exportOnly` problem is a warning, in another color.
    void setProblems(const QList<ScriptCheck::Problem> &problems);
    // Switches the colors, the completion, and the signature hint to the typed script language.
    // The problems that `setProblems()` was given.
    QList<ScriptCheck::Problem> problems() const { return m_problems; }
    // The text of the problems on a line, counting from 1, or an empty string if it has none.
    QString problemAt(int line) const;

    // The ids of the elements on the open screen, so they get a color.
    void setIds(const QSet<QString> &ids);
    // What the completion and the help know about the screen.
    void setScope(const ScriptIntel::Scope &scope);
    // The completion list and the hint of this editor.
    ScriptAssist *assist() const { return m_assist; }
    // The width of the line numbers column. The gutter widget calls the next two.
    int gutterWidth() const;
    // Draws the line numbers and the marks for problems.
    void paintGutter(QPaintEvent *event);
    // Selects the line that was clicked in the gutter.
    void gutterPressed(QMouseEvent *event);

signals:
    // Ctrl+F (`replace` is false) or Ctrl+H (true) was pressed.
    void findRequested(bool replace);
    // Ctrl+G was pressed.
    void goToLineRequested();
    // F3 (`backward` is false) or Shift+F3 (true) was pressed.
    void findNextRequested(bool backward);
    // Esc was pressed and the completion list had nothing to close.
    void escapePressed();

public:
    // The spaces in one level of indent.
    static constexpr int kIndent = 4;

protected:
    void resizeEvent(QResizeEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    bool event(QEvent *event) override;

private slots:
    void updateGutterWidth();
    void updateGutter(const QRect &rect, int dy);
    void refreshSelections();
    void applyTheme();

private:
    std::function<QString()> m_starter;
    void editKey(QKeyEvent *event);
    void handleReturn();
    void handleTab();
    void handleBacktab();
    bool handleBackspace();
    bool handleClosingBrace();
    bool handleAutoClose(QKeyEvent *event);
    bool handleTypeThrough(QKeyEvent *event);
    int matchingBracket(int position) const;

    QWidget *m_gutter;
    ScriptHighlighter *m_highlighter;
    ScriptAssist *m_assist;

    QList<ScriptCheck::Problem> m_problems;
};
