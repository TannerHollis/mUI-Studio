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
#include <QSet>

class ScriptAssist;
class ScriptHighlighter;

class ScriptEdit : public QPlainTextEdit {
    Q_OBJECT
public:
    explicit ScriptEdit(QWidget *parent = nullptr);

    // Selects line `line`, counting from 1, and scrolls to it.
    void goToLine(int line);

    // Underlines the lines that have a problem. Hover over one to read it. They stay until you
    // call this again. An `exportOnly` problem is a warning, in another color.
    void setProblems(const QList<ScriptCheck::Problem> &problems);
    QList<ScriptCheck::Problem> problems() const { return m_problems; }
    QString problemAt(int line) const;

    // The ids of the elements on the open screen, so they get a color.
    void setIds(const QSet<QString> &ids);
    // What the completion and the help know about the screen.
    void setScope(const ScriptIntel::Scope &scope);
    ScriptAssist *assist() const { return m_assist; }
    int gutterWidth() const;
    void paintGutter(QPaintEvent *event);
    void gutterPressed(QMouseEvent *event);

signals:
    void findRequested(bool replace);
    void goToLineRequested();
    void findNextRequested(bool backward);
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
    void focusOutEvent(QFocusEvent *event) override;
    bool event(QEvent *event) override;

private slots:
    void updateGutterWidth();
    void updateGutter(const QRect &rect, int dy);
    void refreshSelections();
    void applyTheme();

private:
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
