#include "ui/ScriptAssist.h"

#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QScreen>
#include <QScrollBar>
#include <QTextCursor>
#include <QVBoxLayout>

#include "ui/ScriptEdit.h"
#include "ui/ThemeManager.h"

namespace {

QString kindGlyph(ScriptIntel::ItemKind k)
{
    using K = ScriptIntel::ItemKind;
    switch (k) {
    case K::Keyword: return QStringLiteral("k");
    case K::Function: return QStringLiteral("ƒ");
    case K::Method: return QStringLiteral("m");
    case K::Member: return QStringLiteral("p");
    case K::Element: return QStringLiteral("◻");
    case K::Variable: return QStringLiteral("v");
    case K::Event: return QStringLiteral("e");
    case K::Constant: return QStringLiteral("c");
    }
    return QString();
}

QString frameStyle()
{
    const ThemeColors &c = ThemeManager::instance().colors();
    return QStringLiteral("QFrame#assist { background: %1; border: 1px solid %2; }"
                          "QListWidget { background: %1; color: %3; border: 0; outline: 0; }"
                          "QListWidget::item { padding: 2px 6px; }"
                          "QListWidget::item:selected { background: %4; color: %5; }"
                          "QLabel { color: %6; }")
        .arg(c.window.name(), c.border.name(), c.text.name(), c.accent.name(), c.accentText.name(), c.textDim.name());
}

}  // namespace

ScriptAssist::ScriptAssist(ScriptEdit *editor) : QObject(editor), m_edit(editor)
{
    // Popups of their own, so that a short editor, such as the Script dock, doesn't clip them.
    m_list = new QFrame(editor, Qt::ToolTip | Qt::FramelessWindowHint);
    m_list->setAttribute(Qt::WA_ShowWithoutActivating);
    m_list->setObjectName("assist");
    m_list->setFocusPolicy(Qt::NoFocus);
    auto *layout = new QVBoxLayout(m_list);
    layout->setContentsMargins(1, 1, 1, 1);
    layout->setSpacing(0);
    m_rows = new QListWidget;
    m_rows->setFocusPolicy(Qt::NoFocus);
    m_rows->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_rows->setUniformItemSizes(true);
    layout->addWidget(m_rows);
    m_doc = new QLabel;
    m_doc->setWordWrap(true);
    m_doc->setContentsMargins(8, 4, 8, 4);
    layout->addWidget(m_doc);
    m_list->hide();

    m_hint = new QLabel(editor, Qt::ToolTip | Qt::FramelessWindowHint);
    m_hint->setAttribute(Qt::WA_ShowWithoutActivating);
    m_hint->setObjectName("assist");
    m_hint->setTextFormat(Qt::RichText);
    m_hint->setContentsMargins(8, 3, 8, 3);
    m_hint->setFocusPolicy(Qt::NoFocus);
    m_hint->hide();

    connect(m_rows, &QListWidget::currentRowChanged, this, [this] { showDoc(); });
    connect(m_rows, &QListWidget::itemClicked, this, [this] { accept(); m_edit->setFocus(); });
    auto restyle = [this] {
        m_list->setStyleSheet(frameStyle());
        const ThemeColors &c = ThemeManager::instance().colors();
        m_hint->setStyleSheet(QStringLiteral("QLabel#assist { background: %1; color: %2; border: 1px solid %3; }")
                                  .arg(c.window.name(), c.text.name(), c.border.name()));
    };
    restyle();
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, restyle);
}

bool ScriptAssist::listVisible() const { return m_list->isVisible(); }
int ScriptAssist::currentRow() const { return m_rows->currentRow(); }

QStringList ScriptAssist::listedLabels() const
{
    QStringList out;
    for (const auto &i : m_items) out << i.label;
    return out;
}

QString ScriptAssist::hintText() const { return m_hint->isVisible() ? m_hint->text() : QString(); }

void ScriptAssist::hideList() { m_list->hide(); }

void ScriptAssist::showCompletion(bool force)
{
    const QTextCursor c = m_edit->textCursor();
    const QString text = m_edit->toPlainText();
    const ScriptIntel::Context ctx = m_typed ? ScriptIntel::typedContextAt(text, c.position()) : ScriptIntel::contextAt(text, c.position());
    if (ctx.kind == ScriptIntel::Context::None || (!force && ctx.prefix.isEmpty() && ctx.kind != ScriptIntel::Context::Member && ctx.kind != ScriptIntel::Context::FindId && ctx.kind != ScriptIntel::Context::AssetName)) {
        hideList();
        return;
    }
    m_items = m_typed ? ScriptIntel::completeTyped(text, c.position(), m_scope) : ScriptIntel::complete(text, c.position(), m_scope);
    if (m_items.isEmpty()) {
        hideList();
        return;
    }
    m_rows->clear();
    for (const auto &it : m_items) {
        auto *row = new QListWidgetItem(QStringLiteral("%1  %2    %3").arg(kindGlyph(it.kind), it.label, it.detail));
        m_rows->addItem(row);
    }
    m_rows->setCurrentRow(0);
    m_rows->setMinimumWidth(320);
    const int shown = qMin(int(m_items.size()), 8);
    m_rows->setFixedHeight(shown * m_rows->sizeHintForRow(0) + 4);
    m_list->setFixedWidth(360);
    m_list->adjustSize();
    place(m_list, false);
    m_list->show();
    m_list->raise();
    showDoc();
}

void ScriptAssist::showDoc()
{
    const int row = m_rows->currentRow();
    if (row < 0 || row >= m_items.size()) {
        m_doc->clear();
        return;
    }
    const auto &it = m_items[row];
    m_doc->setText(it.doc + (it.runtimeOnly ? QObject::tr(" (Not in the static C export.)") : QString()));
    m_doc->setVisible(!m_doc->text().isEmpty());
    m_list->adjustSize();
}

void ScriptAssist::move(int rows)
{
    const int n = m_rows->count();
    if (!n) return;
    m_rows->setCurrentRow(qBound(0, m_rows->currentRow() + rows, n - 1));
}

bool ScriptAssist::accept()
{
    const int row = m_rows->currentRow();
    if (!m_list->isVisible() || row < 0 || row >= m_items.size()) return false;
    const ScriptIntel::Item it = m_items[row];
    hideList();                  // before the edit, so that moving the cursor doesn't reopen it
    const QString text = m_edit->toPlainText();
    QTextCursor c = m_edit->textCursor();
    const ScriptIntel::Context ctx = m_typed ? ScriptIntel::typedContextAt(text, c.position()) : ScriptIntel::contextAt(text, c.position());
    c.beginEditBlock();
    c.setPosition(ctx.prefixStart);
    c.setPosition(m_edit->textCursor().position(), QTextCursor::KeepAnchor);
    c.insertText(it.insert);
    c.endEditBlock();
    c.setPosition(c.position() - it.caretBack);
    m_edit->setTextCursor(c);
    hideList();
    updateHint();
    return true;
}

bool ScriptAssist::handleKey(QKeyEvent *e)
{
    if (!m_list->isVisible()) return false;
    switch (e->key()) {
    case Qt::Key_Down: move(1); return true;
    case Qt::Key_Up: move(-1); return true;
    case Qt::Key_PageDown: move(7); return true;
    case Qt::Key_PageUp: move(-7); return true;
    case Qt::Key_Tab:
    case Qt::Key_Return:
    case Qt::Key_Enter: return accept();
    case Qt::Key_Escape: hideList(); return true;
    default: return false;
    }
}

// The signature of the call that the cursor is in, with the current argument in bold.
void ScriptAssist::updateHint()
{
    const QTextCursor c = m_edit->textCursor();
    const ScriptIntel::Call call = m_typed ? ScriptIntel::callAtTyped(m_edit->toPlainText(), c.position(), m_scope)
                                           : ScriptIntel::callAt(m_edit->toPlainText(), c.position());
    if (!call.valid) {
        m_hint->hide();
        return;
    }
    QStringList params;
    for (int i = 0; i < call.parameters.size(); ++i) {
        const QString p = call.parameters[i].toHtmlEscaped();
        params << (i == call.argument ? QStringLiteral("<b>%1</b>").arg(p) : p);
    }
    QString html = (call.base.isEmpty() ? QString() : call.base.toHtmlEscaped() + QLatin1Char('.')) + call.name.toHtmlEscaped() + QStringLiteral("(") +
                   params.join(QStringLiteral(", ")) + QStringLiteral(")");
    if (!call.result.isEmpty()) html += QStringLiteral(" → ") + call.result.toHtmlEscaped();
    if (call.runtimeOnly) html += QStringLiteral("  <i>%1</i>").arg(QObject::tr("not in the C export"));
    m_hint->setText(html);
    m_hint->adjustSize();
    place(m_hint, true);
    m_hint->show();
    m_hint->raise();
}

// Puts a popup next to the cursor: under the line, or above it if there isn't room below. It stays on the screen.
void ScriptAssist::place(QWidget *w, bool above)
{
    const QRect r = m_edit->cursorRect();
    const QRect screen = m_edit->screen()->availableGeometry();
    const QPoint below = m_edit->viewport()->mapToGlobal(r.bottomLeft()) + QPoint(0, 2);
    const QPoint over = m_edit->viewport()->mapToGlobal(r.topLeft()) - QPoint(0, w->height() + 2);
    QPoint p = (above || below.y() + w->height() > screen.bottom()) ? over : below;
    p.setX(qBound(screen.left(), p.x(), qMax(screen.left(), screen.right() - w->width())));
    p.setY(qBound(screen.top(), p.y(), qMax(screen.top(), screen.bottom() - w->height())));
    w->move(p);
}

QRect ScriptAssist::listGeometry() const { return m_list->geometry(); }          // in screen coordinates
int ScriptAssist::firstVisibleRow() const { return m_rows->indexAt(QPoint(4, 2)).row(); }
QWidget *ScriptAssist::rowsViewport() const { return m_rows->viewport(); }
QPoint ScriptAssist::rowCenter(int row) const { return m_rows->visualItemRect(m_rows->item(row)).center(); }
QString ScriptAssist::listStyle() const { return m_list->styleSheet(); }
void ScriptAssist::hideAll() { m_list->hide(); m_hint->hide(); }
