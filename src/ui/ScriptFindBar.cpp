// SPDX-License-Identifier: GPL-3.0-only
#include "ui/ScriptFindBar.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QGuiApplication>
#include <QPushButton>
#include <QSpinBox>
#include <QTextDocument>
#include <QVBoxLayout>

#include "ui/ScriptEdit.h"
#include "ui/ThemeManager.h"

namespace {
QPushButton *button(const QString &text, const QString &tip)
{
    auto *b = new QPushButton(text);
    b->setToolTip(tip);
    b->setFocusPolicy(Qt::NoFocus);
    return b;
}
}  // namespace

ScriptFindBar::ScriptFindBar(ScriptEdit *editor, QWidget *parent) : QWidget(parent), m_edit(editor)
{
    auto *col = new QVBoxLayout(this);
    col->setContentsMargins(8, 4, 8, 4);
    col->setSpacing(4);

    m_findRow = new QWidget;
    auto *f = new QHBoxLayout(m_findRow);
    f->setContentsMargins(0, 0, 0, 0);
    m_find = new QLineEdit;
    m_find->setPlaceholderText(tr("Find"));
    m_find->setClearButtonEnabled(true);
    f->addWidget(m_find, 1);
    m_case = new QCheckBox(tr("Aa"));
    m_case->setToolTip(tr("Match case"));
    m_word = new QCheckBox(tr("Word"));
    m_word->setToolTip(tr("Whole word"));
    m_count = new QLabel;
    auto *prev = button(QStringLiteral("↑"), tr("Previous match (Shift+F3)"));
    auto *next = button(QStringLiteral("↓"), tr("Next match (F3)"));
    auto *close = button(QStringLiteral("✕"), tr("Close (Esc)"));
    f->addWidget(m_case);
    f->addWidget(m_word);
    f->addWidget(m_count);
    f->addWidget(prev);
    f->addWidget(next);
    f->addWidget(close);
    col->addWidget(m_findRow);

    m_replaceRow = new QWidget;
    auto *r = new QHBoxLayout(m_replaceRow);
    r->setContentsMargins(0, 0, 0, 0);
    m_replace = new QLineEdit;
    m_replace->setPlaceholderText(tr("Replace with"));
    r->addWidget(m_replace, 1);
    auto *one = button(tr("Replace"), tr("Replace this match (Enter)"));
    auto *all = button(tr("Replace all"), tr("Replace every match"));
    r->addWidget(one);
    r->addWidget(all);
    col->addWidget(m_replaceRow);

    m_lineRow = new QWidget;
    auto *l = new QHBoxLayout(m_lineRow);
    l->setContentsMargins(0, 0, 0, 0);
    l->addWidget(new QLabel(tr("Go to line")));
    m_line = new QSpinBox;
    m_line->setMinimum(1);
    l->addWidget(m_line);
    auto *go = button(tr("Go"), tr("Go to the line (Enter)"));
    l->addWidget(go);
    l->addStretch();
    col->addWidget(m_lineRow);

    connect(m_find, &QLineEdit::textChanged, this, [this] { updateCount(); findNext(false); });
    connect(m_find, &QLineEdit::returnPressed, this, [this] { findNext(QGuiApplication::keyboardModifiers() & Qt::ShiftModifier); });
    connect(m_replace, &QLineEdit::returnPressed, this, [this] { replaceOne(); });
    connect(m_case, &QCheckBox::toggled, this, &ScriptFindBar::updateCount);
    connect(m_word, &QCheckBox::toggled, this, &ScriptFindBar::updateCount);
    connect(next, &QPushButton::clicked, this, [this] { findNext(false); });
    connect(prev, &QPushButton::clicked, this, [this] { findNext(true); });
    connect(one, &QPushButton::clicked, this, [this] { replaceOne(); });
    connect(all, &QPushButton::clicked, this, [this] { replaceAll(); });
    connect(go, &QPushButton::clicked, this, [this] { m_edit->goToLine(m_line->value()); m_edit->setFocus(); });
    connect(m_line, &QSpinBox::editingFinished, this, [] {});
    connect(close, &QPushButton::clicked, this, [this] { hide(); m_edit->setFocus(); });
    connect(m_edit, &QPlainTextEdit::textChanged, this, [this] { if (isVisible()) updateCount(); });

    // The editor's shortcuts.
    connect(m_edit, &ScriptEdit::findRequested, this, [this](bool replace) { open(replace ? Mode::Replace : Mode::Find); });
    connect(m_edit, &ScriptEdit::goToLineRequested, this, [this] { open(Mode::GoToLine); });
    connect(m_edit, &ScriptEdit::findNextRequested, this, [this](bool backward) { findNext(backward); });
    connect(m_edit, &ScriptEdit::escapePressed, this, [this] { if (isVisible()) hide(); });
    m_find->installEventFilter(this);
    m_replace->installEventFilter(this);
    m_line->installEventFilter(this);
    hide();
}

QTextDocument::FindFlags ScriptFindBar::flags(bool backward) const
{
    QTextDocument::FindFlags f;
    if (backward) f |= QTextDocument::FindBackward;
    if (m_case->isChecked()) f |= QTextDocument::FindCaseSensitively;
    if (m_word->isChecked()) f |= QTextDocument::FindWholeWords;
    return f;
}

void ScriptFindBar::showRows(Mode mode)
{
    m_findRow->setVisible(mode != Mode::GoToLine);
    m_replaceRow->setVisible(mode == Mode::Replace);
    m_lineRow->setVisible(mode == Mode::GoToLine);
}

void ScriptFindBar::open(Mode mode)
{
    showRows(mode);
    show();
    if (mode == Mode::GoToLine) {
        m_line->setMaximum(qMax(1, m_edit->blockCount()));
        m_line->setValue(m_edit->textCursor().blockNumber() + 1);
        m_line->setFocus();
        m_line->selectAll();
        return;
    }
    // Start from the selected text, if it is on one line.
    const QString sel = m_edit->textCursor().selectedText();
    if (!sel.isEmpty() && !sel.contains(QChar::ParagraphSeparator)) m_find->setText(sel);
    m_find->setFocus();
    m_find->selectAll();
    updateCount();
}

int ScriptFindBar::matchCount() const
{
    if (m_find->text().isEmpty()) return 0;
    int n = 0;
    QTextCursor c(m_edit->document());
    const auto f = flags(false);
    for (;;) {
        c = m_edit->document()->find(m_find->text(), c, f);
        if (c.isNull()) break;
        ++n;
    }
    return n;
}

void ScriptFindBar::updateCount()
{
    if (m_find->text().isEmpty()) { m_count->clear(); return; }
    const int n = matchCount();
    m_count->setText(n ? tr("%n match(es)", nullptr, n) : tr("No matches"));
    const ThemeColors &c = ThemeManager::instance().colors();
    m_count->setStyleSheet(QStringLiteral("color: %1;").arg((n ? c.textDim : c.error).name()));
}

// Finds the next match from the cursor, and wraps around the ends of the text.
void ScriptFindBar::findNext(bool backward)
{
    const QString what = m_find->text();
    if (what.isEmpty()) return;
    QTextCursor from = m_edit->textCursor();
    // Typing in the box finds from the start of the current match, so that the match stays put until it stops matching.
    QTextCursor found = m_edit->document()->find(what, from, flags(backward));
    if (found.isNull()) {
        QTextCursor edge(m_edit->document());
        edge.movePosition(backward ? QTextCursor::End : QTextCursor::Start);
        found = m_edit->document()->find(what, edge, flags(backward));
    }
    if (!found.isNull()) {
        m_edit->setTextCursor(found);
        m_edit->centerCursor();
    }
}

bool ScriptFindBar::replaceOne()
{
    const QString what = m_find->text();
    QTextCursor c = m_edit->textCursor();
    const bool cs = m_case->isChecked();
    if (what.isEmpty() || !c.hasSelection() || c.selectedText().compare(what, cs ? Qt::CaseSensitive : Qt::CaseInsensitive) != 0) {
        findNext(false);               // not on a match yet: go to one first
        return false;
    }
    c.insertText(m_replace->text());
    m_edit->setTextCursor(c);
    findNext(false);
    updateCount();
    return true;
}

int ScriptFindBar::replaceAll()
{
    const QString what = m_find->text();
    if (what.isEmpty()) return 0;
    QTextCursor edit(m_edit->document());
    edit.beginEditBlock();
    int n = 0;
    QTextCursor c(m_edit->document());
    const auto f = flags(false);
    for (;;) {
        c = m_edit->document()->find(what, c, f);
        if (c.isNull()) break;
        c.insertText(m_replace->text());
        ++n;
    }
    edit.endEditBlock();
    updateCount();
    return n;
}

bool ScriptFindBar::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) {
        hide();
        m_edit->setFocus();
        return true;
    }
    if (e->type() == QEvent::KeyPress && o == m_line) {
        const int k = static_cast<QKeyEvent *>(e)->key();
        if (k == Qt::Key_Return || k == Qt::Key_Enter) {
            m_edit->goToLine(m_line->value());
            m_edit->setFocus();
            return true;
        }
    }
    return QWidget::eventFilter(o, e);
}
