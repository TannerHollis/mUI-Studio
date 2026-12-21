// SPDX-License-Identifier: GPL-3.0-only
// Adapted from CodeBlockTextEdit in the LogicElementsUI repository
// (src/dialogs/CodeBlockTextEdit.cpp). See ScriptEdit.h.
#include "ui/ScriptEdit.h"

#include <QContextMenuEvent>
#include <QHelpEvent>
#include <QMenu>
#include <QKeyEvent>
#include <QPainter>
#include <QTextBlock>
#include <QToolTip>

#include "ui/ScriptAssist.h"
#include "ui/ScriptHighlighter.h"
#include "ui/ThemeManager.h"

namespace {

// The line numbers sit in a child widget that the editor makes room for.
class Gutter : public QWidget {
public:
    explicit Gutter(ScriptEdit *editor) : QWidget(editor), m_editor(editor) {}
    QSize sizeHint() const override { return QSize(m_editor->gutterWidth(), 0); }

protected:
    void paintEvent(QPaintEvent *e) override { m_editor->paintGutter(e); }
    void mousePressEvent(QMouseEvent *e) override { m_editor->gutterPressed(e); }

private:
    ScriptEdit *m_editor;
};

QString indentOf(const QString &line)
{
    int n = 0;
    while (n < line.size() && (line[n] == QLatin1Char(' ') || line[n] == QLatin1Char('\t'))) ++n;
    return line.left(n);
}

}  // namespace

ScriptEdit::ScriptEdit(QWidget *parent)
    : QPlainTextEdit(parent), m_gutter(new Gutter(this)), m_highlighter(new ScriptHighlighter(document())), m_assist(new ScriptAssist(this))
{
    QFont f;
    f.setFamilies({ "Cascadia Mono", "Consolas", "Menlo", "monospace" });
    f.setStyleHint(QFont::Monospace);
    f.setPointSizeF(10);
    setFont(f);
    setTabStopDistance(fontMetrics().horizontalAdvance(QLatin1Char(' ')) * kIndent);
    setLineWrapMode(NoWrap);
    setFrameShape(QFrame::NoFrame);
    // Studio's undo stack owns undo, so that Ctrl+Z works across the whole window.
    setUndoRedoEnabled(false);

    connect(this, &QPlainTextEdit::blockCountChanged, this, &ScriptEdit::updateGutterWidth);
    connect(this, &QPlainTextEdit::updateRequest, this, &ScriptEdit::updateGutter);
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, &ScriptEdit::refreshSelections);
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this] {
        if (m_assist->listVisible()) m_assist->showCompletion(false);
        m_assist->updateHint();
    });
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, &ScriptEdit::applyTheme);
    updateGutterWidth();
    applyTheme();
}

// ---------------------------------------------------------------------- gutter

int ScriptEdit::gutterWidth() const
{
    int digits = 2;
    for (int n = qMax(1, blockCount()); n >= 100; n /= 10) ++digits;
    return 18 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
}

void ScriptEdit::updateGutterWidth() { setViewportMargins(gutterWidth(), 0, 0, 0); }

void ScriptEdit::updateGutter(const QRect &rect, int dy)
{
    if (dy) m_gutter->scroll(0, dy);
    else m_gutter->update(0, rect.y(), m_gutter->width(), rect.height());
    if (rect.contains(viewport()->rect())) updateGutterWidth();
}

void ScriptEdit::resizeEvent(QResizeEvent *e)
{
    QPlainTextEdit::resizeEvent(e);
    const QRect cr = contentsRect();
    m_gutter->setGeometry(QRect(cr.left(), cr.top(), gutterWidth(), cr.height()));
}

void ScriptEdit::paintGutter(QPaintEvent *event)
{
    const ThemeColors &c = ThemeManager::instance().colors();
    QPainter p(m_gutter);
    p.fillRect(event->rect(), c.gutter);
    p.setPen(c.border);
    p.drawLine(m_gutter->width() - 1, event->rect().top(), m_gutter->width() - 1, event->rect().bottom());

    QTextBlock block = firstVisibleBlock();
    int number = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());
    const int current = textCursor().blockNumber();
    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            QFont f = font();
            f.setBold(number == current);
            p.setFont(f);
            p.setPen(number == current ? c.text : c.gutterText);
            bool hasError = false, hasWarning = false;
            for (const ScriptCheck::Problem &pr : m_problems)
                if (pr.line == number + 1) (pr.exportOnly ? hasWarning : hasError) = true;
            if (hasError || hasWarning) {
                p.setPen(Qt::NoPen);
                p.setBrush(hasError ? c.error : c.warning);
                p.drawEllipse(QPoint(7, top + fontMetrics().height() / 2), 3, 3);
                p.setPen(number == current ? c.text : c.gutterText);
            }
            p.drawText(0, top, m_gutter->width() - 8, fontMetrics().height(), Qt::AlignRight | Qt::AlignVCenter,
                       QString::number(number + 1));
        }
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++number;
    }
}

// A click on a line number selects the line.
void ScriptEdit::gutterPressed(QMouseEvent *event)
{
    QTextBlock block = firstVisibleBlock();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    while (block.isValid()) {
        const int bottom = top + qRound(blockBoundingRect(block).height());
        if (event->pos().y() >= top && event->pos().y() <= bottom) {
            QTextCursor c(block);
            c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
            setTextCursor(c);
            return;
        }
        block = block.next();
        top = bottom;
    }
}

void ScriptEdit::goToLine(int line)
{
    const QTextBlock block = document()->findBlockByNumber(qBound(1, line, blockCount()) - 1);
    QTextCursor c(block);
    c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    setTextCursor(c);
    centerCursor();
}

// ---------------------------------------------------------------------- colors

void ScriptEdit::applyTheme()
{
    const ThemeColors &c = ThemeManager::instance().colors();
    setStyleSheet(QStringLiteral("QPlainTextEdit { background: %1; color: %2; selection-background-color: %3; selection-color: %4; border: 0; }")
                      .arg(c.editor.name(), c.text.name(), c.accent.name(), c.accentText.name()));
    refreshSelections();
    m_gutter->update();
}

void ScriptEdit::setProblems(const QList<ScriptCheck::Problem> &problems)
{
    m_problems = problems;
    refreshSelections();
}

// The line with the cursor, the bracket that matches the one at the cursor, and the marks.
void ScriptEdit::refreshSelections()
{
    const ThemeColors &c = ThemeManager::instance().colors();
    QList<QTextEdit::ExtraSelection> all;
    if (!isReadOnly()) {
        QTextEdit::ExtraSelection line;
        line.format.setBackground(c.currentLine);
        line.format.setProperty(QTextFormat::FullWidthSelection, true);
        line.cursor = textCursor();
        line.cursor.clearSelection();
        all << line;
    }
    const int pos = textCursor().position();
    for (int at : { pos, pos - 1 }) {
        const int other = at >= 0 ? matchingBracket(at) : -1;
        if (other < 0) continue;
        for (int p : { at, other }) {
            QTextEdit::ExtraSelection mark;
            mark.format.setBackground(c.matchingBracket);
            mark.cursor = QTextCursor(document());
            mark.cursor.setPosition(p);
            mark.cursor.setPosition(p + 1, QTextCursor::KeepAnchor);
            all << mark;
        }
        break;
    }
    for (const ScriptCheck::Problem &p : m_problems) {
        const QTextBlock block = document()->findBlockByNumber(p.line - 1);
        if (!block.isValid()) continue;
        QTextEdit::ExtraSelection mark;
        mark.format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
        mark.format.setUnderlineColor(p.exportOnly || p.warning ? c.warning : c.error);
        mark.cursor = QTextCursor(block);
        const int end = block.length() - 1;
        const int from = p.column > 0 ? p.column - 1 : 0;
        if (p.length > 0 && from < end) {       // mark the part that is wrong
            mark.cursor.setPosition(block.position() + from);
            mark.cursor.setPosition(block.position() + qMin(end, from + p.length), QTextCursor::KeepAnchor);
        } else {                                // no part, or it is past the end: mark the line
            mark.cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        }
        if (mark.cursor.hasSelection()) all << mark;
    }
    setExtraSelections(all);
    m_gutter->update();
}

// Returns the position of the bracket that pairs with the one at `position`, or -1.
int ScriptEdit::matchingBracket(int position) const
{
    const QString text = document()->toPlainText();
    if (position < 0 || position >= text.size()) return -1;
    static const QString open = QStringLiteral("([{"), close = QStringLiteral(")]}");
    const QChar ch = text[position];
    int kind = open.indexOf(ch), step = 1;
    if (kind < 0) {
        kind = close.indexOf(ch);
        step = -1;
    }
    if (kind < 0) return -1;
    const QChar same = step > 0 ? open[kind] : close[kind], other = step > 0 ? close[kind] : open[kind];
    int depth = 0;
    for (int i = position; i >= 0 && i < text.size(); i += step) {
        if (text[i] == same) ++depth;
        else if (text[i] == other && --depth == 0) return i;
    }
    return -1;
}

// ------------------------------------------------------------------------ keys

void ScriptEdit::keyPressEvent(QKeyEvent *e)
{
    if (m_assist->handleKey(e)) return;
    if (e->matches(QKeySequence::Find)) { emit findRequested(false); return; }
    if (e->key() == Qt::Key_H && (e->modifiers() & Qt::ControlModifier)) { emit findRequested(true); return; }
    if (e->key() == Qt::Key_G && (e->modifiers() & Qt::ControlModifier)) { emit goToLineRequested(); return; }
    if (e->key() == Qt::Key_F3) { emit findNextRequested(e->modifiers() & Qt::ShiftModifier); return; }
    if (e->key() == Qt::Key_Escape) emit escapePressed();
    if (e->key() == Qt::Key_Space && (e->modifiers() & Qt::ControlModifier)) {
        m_assist->showCompletion(true);
        return;
    }
    editKey(e);
    // Typing a word or a dot opens the list.
    if (!e->text().isEmpty() && (e->text()[0].isLetterOrNumber() || e->text()[0] == QLatin1Char('_') || e->text()[0] == QLatin1Char('.') || e->text()[0] == QLatin1Char('"') || e->text()[0] == QLatin1Char('\'')))
        m_assist->showCompletion(false);
    m_assist->updateHint();
}

void ScriptEdit::focusOutEvent(QFocusEvent *e)
{
    m_assist->hideList();
    QPlainTextEdit::focusOutEvent(e);
}

void ScriptEdit::setScope(const ScriptIntel::Scope &scope) { m_assist->setScope(scope); }

void ScriptEdit::insertStarter()
{
    if (!m_starter) return;
    QTextCursor c(document());
    c.beginEditBlock();
    c.insertText(m_starter() + QLatin1Char('\n'));
    c.endEditBlock();
}

void ScriptEdit::contextMenuEvent(QContextMenuEvent *event)
{
    QMenu *menu = createStandardContextMenu();
    // A script that is empty shows the sections already. One that has text can have them added above it.
    if (m_starter && !isReadOnly() && !toPlainText().trimmed().isEmpty()) {
        menu->addSeparator();
        QAction *insert = menu->addAction(tr("Insert Starter Sections"));
        insert->setObjectName("insertStarter");
        connect(insert, &QAction::triggered, this, &ScriptEdit::insertStarter);
    }
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->popup(event->globalPos());
}

void ScriptEdit::editKey(QKeyEvent *e)
{
    switch (e->key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter: handleReturn(); return;
    case Qt::Key_Tab:
        if (e->modifiers() & Qt::ControlModifier) break;
        handleTab();
        return;
    case Qt::Key_Backtab: handleBacktab(); return;
    case Qt::Key_Backspace:
        if (handleBackspace()) return;
        break;
    default: break;
    }
    if (handleTypeThrough(e)) return;
    if (e->text() == QLatin1String("}") && handleClosingBrace()) return;
    if (handleAutoClose(e)) return;
    QPlainTextEdit::keyPressEvent(e);
}

// Typing an opening bracket or quote writes the pair. With text selected, it wraps the text.
bool ScriptEdit::handleAutoClose(QKeyEvent *e)
{
    if (e->text().isEmpty() || (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier))) return false;
    const QChar ch = e->text().at(0);
    QChar closing;
    switch (ch.unicode()) {
    case '(': closing = QLatin1Char(')'); break;
    case '[': closing = QLatin1Char(']'); break;
    case '{': closing = QLatin1Char('}'); break;
    case '"': closing = QLatin1Char('"'); break;
    case '\'': closing = QLatin1Char('\''); break;
    default: return false;
    }
    QTextCursor c = textCursor();
    if (c.hasSelection()) {
        const int start = c.selectionStart(), end = c.selectionEnd();
        const QString selected = c.selectedText();
        c.beginEditBlock();
        c.insertText(QString(ch) + selected + QString(closing));
        c.endEditBlock();
        c.setPosition(start + 1);
        c.setPosition(end + 1, QTextCursor::KeepAnchor);
        setTextCursor(c);
        return true;
    }
    const QString line = c.block().text();
    const int at = c.positionInBlock();
    const QChar after = at < line.size() ? line[at] : QChar();
    if ((ch == QLatin1Char('"') || ch == QLatin1Char('\'')) && after == ch) {      // step over the closing quote
        c.movePosition(QTextCursor::Right);
        setTextCursor(c);
        return true;
    }
    // A quote after a letter is an apostrophe or the end of a string, so it doesn't pair.
    const QChar before = at > 0 ? line[at - 1] : QChar();
    if ((ch == QLatin1Char('"') || ch == QLatin1Char('\'')) && before.isLetterOrNumber()) return false;
    const bool room = after.isNull() || after.isSpace() || QStringLiteral(")]};,:").contains(after);
    if (!room) return false;
    c.beginEditBlock();
    c.insertText(QString(ch) + QString(closing));
    c.endEditBlock();
    c.movePosition(QTextCursor::Left);
    setTextCursor(c);
    return true;
}

// Typing a closing bracket in front of the same bracket moves past it.
bool ScriptEdit::handleTypeThrough(QKeyEvent *e)
{
    if (e->text().isEmpty()) return false;
    const QChar ch = e->text().at(0);
    if (ch != QLatin1Char(')') && ch != QLatin1Char(']') && ch != QLatin1Char('}')) return false;
    QTextCursor c = textCursor();
    if (c.hasSelection()) return false;
    const QString line = c.block().text();
    const int at = c.positionInBlock();
    if (at >= line.size() || line[at] != ch) return false;
    c.movePosition(QTextCursor::Right);
    setTextCursor(c);
    return true;
}

bool ScriptEdit::handleBackspace()
{
    QTextCursor c = textCursor();
    if (c.hasSelection()) return false;
    const QString line = c.block().text();
    const int at = c.positionInBlock();
    if (at > 0 && at < line.size()) {            // an empty pair goes in one step
        static const QStringList pairs = { "()", "[]", "{}", "\"\"", "''" };
        if (pairs.contains(QString(line[at - 1]) + line[at])) {
            c.beginEditBlock();
            c.deleteChar();
            c.deletePreviousChar();
            c.endEditBlock();
            setTextCursor(c);
            return true;
        }
    }
    const QString before = line.left(at);
    if (!before.isEmpty() && before.trimmed().isEmpty()) {      // in the indent, back up to the last stop
        int n = before.size() % kIndent;
        if (n == 0) n = kIndent;
        c.beginEditBlock();
        for (int i = 0; i < n; ++i) c.deletePreviousChar();
        c.endEditBlock();
        setTextCursor(c);
        return true;
    }
    return false;
}

// Keeps the indent of the line, and adds a level after an opening brace. Between
// a pair of braces, it puts the closing brace on its own line.
void ScriptEdit::handleReturn()
{
    QTextCursor c = textCursor();
    c.beginEditBlock();
    if (c.hasSelection()) c.removeSelectedText();
    const QString line = c.block().text();
    const int at = c.positionInBlock();
    const QString before = line.left(at), after = line.mid(at);
    const QString base = indentOf(before);
    const QString step(kIndent, QLatin1Char(' '));
    if (before.trimmed().endsWith(QLatin1Char('{')) && after.trimmed().startsWith(QLatin1Char('}'))) {
        c.insertText(QStringLiteral("\n") + base + step + QStringLiteral("\n") + base);
        c.movePosition(QTextCursor::PreviousBlock);
        c.movePosition(QTextCursor::EndOfBlock);
    } else {
        c.insertText(QStringLiteral("\n") + base + (before.trimmed().endsWith(QLatin1Char('{')) ? step : QString()));
    }
    c.endEditBlock();
    setTextCursor(c);
    ensureCursorVisible();
}

void ScriptEdit::handleTab()
{
    QTextCursor c = textCursor();
    if (!c.hasSelection()) {
        c.insertText(QString(kIndent - c.positionInBlock() % kIndent, QLatin1Char(' ')));
        setTextCursor(c);
        return;
    }
    const int first = document()->findBlock(c.selectionStart()).blockNumber();
    const int last = document()->findBlock(c.selectionEnd()).blockNumber();
    c.beginEditBlock();
    for (int b = first; b <= last; ++b) {
        QTextCursor line(document()->findBlockByNumber(b));
        line.insertText(QString(kIndent, QLatin1Char(' ')));
    }
    c.endEditBlock();
}

void ScriptEdit::handleBacktab()
{
    QTextCursor c = textCursor();
    const int first = document()->findBlock(c.selectionStart()).blockNumber();
    const int last = document()->findBlock(c.selectionEnd()).blockNumber();
    c.beginEditBlock();
    for (int b = first; b <= last; ++b) {
        const QTextBlock block = document()->findBlockByNumber(b);
        const QString text = block.text();
        int n = 0;
        while (n < kIndent && n < text.size() && text[n] == QLatin1Char(' ')) ++n;
        if (n == 0 && !text.isEmpty() && text[0] == QLatin1Char('\t')) n = 1;
        QTextCursor line(block);
        for (int i = 0; i < n; ++i) line.deleteChar();
    }
    c.endEditBlock();
}

// A closing brace typed at the start of a line moves back one level.
bool ScriptEdit::handleClosingBrace()
{
    QTextCursor c = textCursor();
    const QString before = c.block().text().left(c.positionInBlock());
    if (before.isEmpty() || !before.trimmed().isEmpty()) return false;
    int n = 0;
    if (before.endsWith(QString(kIndent, QLatin1Char(' ')))) n = kIndent;
    else if (before.endsWith(QLatin1Char('\t'))) n = 1;
    if (!n) return false;
    c.beginEditBlock();
    for (int i = 0; i < n; ++i) c.deletePreviousChar();
    c.insertText(QStringLiteral("}"));
    c.endEditBlock();
    setTextCursor(c);
    return true;
}

void ScriptEdit::setIds(const QSet<QString> &ids) { m_highlighter->setIds(ids); }

// What the problems on a line say, one to a row, or nothing.
QString ScriptEdit::problemAt(int line) const
{
    QStringList lines;
    for (const ScriptCheck::Problem &p : m_problems)
        if (p.line == line) lines << (p.exportOnly ? tr("C export: %1") : QStringLiteral("%1")).arg(p.message);
    return lines.join(QLatin1Char('\n'));
}

bool ScriptEdit::event(QEvent *e)
{
    // Ctrl+G goes to a line here, and Ctrl+Shift+G does nothing here, so the window's Group and Ungroup don't take the keys.
    if (e->type() == QEvent::ShortcutOverride) {
        const auto *k = static_cast<QKeyEvent *>(e);
        if (k->key() == Qt::Key_G && (k->modifiers() & Qt::ControlModifier)) { e->accept(); return true; }
    }
    if (e->type() == QEvent::ToolTip) {
        const auto *help = static_cast<QHelpEvent *>(e);
        const QTextCursor c = cursorForPosition(help->pos());
        QString tip = problemAt(c.blockNumber() + 1);
        if (tip.isEmpty()) {
            const ScriptIntel::Help h = ScriptIntel::helpAt(toPlainText(), c.position(), m_assist->scope());
            if (!h.isEmpty()) tip = QStringLiteral("<b>%1</b><br>%2").arg(h.title.toHtmlEscaped(), h.doc.toHtmlEscaped());
        }
        if (tip.isEmpty()) QToolTip::hideText();
        else QToolTip::showText(help->globalPos(), tip, this);
        return true;
    }
    return QPlainTextEdit::event(e);
}

// The popups are in screen coordinates, so anything that moves the text under them closes them.
void ScriptEdit::wheelEvent(QWheelEvent *e)
{
    m_assist->hideAll();
    QPlainTextEdit::wheelEvent(e);
}

void ScriptEdit::mousePressEvent(QMouseEvent *e)
{
    m_assist->hideAll();
    QPlainTextEdit::mousePressEvent(e);
}

void ScriptEdit::hideEvent(QHideEvent *e)
{
    m_assist->hideAll();
    QPlainTextEdit::hideEvent(e);
}
