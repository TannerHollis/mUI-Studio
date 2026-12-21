// SPDX-License-Identifier: GPL-3.0-only
#include "ui/ListEditor.h"

#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QRegularExpression>
#include <QToolButton>
#include <QVBoxLayout>

#include "ui/Theme.h"

namespace {
constexpr int kMaxTracks = 16;       // the most that the compiler takes
constexpr int kMaxButtons = 6;       // the dialog's limit
constexpr int kMaxButtonText = 95;   // the runtime copies 95 letters of the list
constexpr int kVisibleRows = 3;
}

ListEditor::ListEditor(Kind kind, QWidget *parent) : QWidget(parent), m_kind(kind)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(3);
    m_list = new QListWidget;
    m_list->setObjectName("listEditorRows");
    m_list->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed | QAbstractItemView::SelectedClicked);
    m_list->setFixedHeight(kVisibleRows * (m_list->fontMetrics().height() + 12) + 4);
    m_list->setStyleSheet(frame(false));
    v->addWidget(m_list);
    auto *h = new QHBoxLayout;
    h->setSpacing(3);
    auto button = [&](const QString &text, const QString &tip) {
        auto *b = new QToolButton;
        b->setText(text);
        b->setToolTip(tip);
        b->setAutoRaise(true);
        h->addWidget(b);
        return b;
    };
    m_add = button(QStringLiteral("+"), tr("Add"));
    m_remove = button(QStringLiteral("−"), tr("Remove"));
    m_up = button(QStringLiteral("▲"), tr("Move up"));
    m_down = button(QStringLiteral("▼"), tr("Move down"));
    h->addStretch(1);
    v->addLayout(h);

    connect(m_list, &QListWidget::itemChanged, this, &ListEditor::edited);
    connect(m_list, &QListWidget::currentRowChanged, this, [this] { updateButtons(); });
    connect(m_add, &QToolButton::clicked, this, [this] {
        const QString first = m_kind == Kind::Tracks ? QStringLiteral("1fr") : m_kind == Kind::Buttons ? tr("Button") : m_kind == Kind::Items ? tr("Item") : tr("Tab");
        m_quiet = true;
        auto *it = new QListWidgetItem(first);
        it->setFlags(it->flags() | Qt::ItemIsEditable);
        const int at = m_list->currentRow() >= 0 ? m_list->currentRow() + 1 : m_list->count();
        m_list->insertItem(at, it);
        m_list->setCurrentRow(at);
        m_quiet = false;
        emit rowAdded(at);
        send();
        updateButtons();
    });
    connect(m_remove, &QToolButton::clicked, this, [this] {
        const int r = m_list->currentRow();
        if (r < 0) return;
        m_quiet = true;
        delete m_list->takeItem(r);
        m_quiet = false;
        emit rowRemoved(r);
        send();
        updateButtons();
    });
    auto move = [this](int by) {
        const int r = m_list->currentRow(), to = r + by;
        if (r < 0 || to < 0 || to >= m_list->count()) return;
        m_quiet = true;
        QListWidgetItem *it = m_list->takeItem(r);
        m_list->insertItem(to, it);
        m_list->setCurrentRow(to);
        m_quiet = false;
        emit rowMoved(r, to);
        send();
        updateButtons();
    };
    connect(m_up, &QToolButton::clicked, this, [move] { move(-1); });
    connect(m_down, &QToolButton::clicked, this, [move] { move(1); });
    updateButtons();
}

// The box looks like the other editors, with a red border when a row isn't valid.
QString ListEditor::frame(bool bad)
{
    const auto &c = Theme::colors();
    return QStringLiteral("QListWidget { background: %1; border: 1px solid %2; }").arg(c.editor.name(), (bad ? c.error : c.border).name());
}

QSize ListEditor::sizeHint() const
{
    return { 140, m_list->height() + m_add->sizeHint().height() + 3 };
}

QString ListEditor::check(Kind kind, const QString &entry)
{
    const QString t = entry.trimmed();
    switch (kind) {
    case Kind::Tracks: {
        static const QRegularExpression ok(QStringLiteral("^\\d{1,5}(fr)?$"));
        if (!ok.match(t).hasMatch())
            return tr("“%1” isn't a size. Use pixels, such as 40, or shares of the space that is left, such as 1fr.").arg(entry);
        if (t.chopped(t.endsWith(QLatin1String("fr")) ? 2 : 0).toInt() > 30000) return tr("The largest size is 30000.");
        return {};
    }
    case Kind::Buttons:
        if (t.isEmpty()) return tr("A button needs a name.");
        if (t.contains(QLatin1Char(','))) return tr("A button's name can't have a comma, because a comma ends the name.");
        return {};
    case Kind::Titles:
        return {};
    case Kind::Items:
        if (t.isEmpty()) return tr("An item needs a name.");
        if (t.contains(QLatin1Char('|'))) return tr("An item can't have a |, because a | ends the item.");
        return {};
    }
    return {};
}

QString ListEditor::checkList(Kind kind, const QStringList &entries)
{
    if (kind == Kind::Tracks && entries.size() > kMaxTracks) return tr("A grid has at most %1 rows or columns.").arg(kMaxTracks);
    if (kind == Kind::Buttons) {
        if (entries.size() > kMaxButtons) return tr("A dialog has at most %1 buttons.").arg(kMaxButtons);
        if (join(kind, entries).size() > kMaxButtonText) return tr("The names of the buttons are longer than %1 letters in all.").arg(kMaxButtonText);
    }
    if (kind == Kind::Items && entries.size() > 32) return tr("A list box has at most 32 items.");
    return {};
}

QStringList ListEditor::split(Kind kind, const QString &text)
{
    QStringList out;
    if (text.trimmed().isEmpty()) return out;
    for (const QString &p : text.split(QLatin1Char(kind == Kind::Items ? '|' : ',')))
        out << p.trimmed();
    return out;
}

QString ListEditor::join(Kind kind, const QStringList &entries)
{
    return entries.join(QLatin1Char(kind == Kind::Items ? '|' : ','));
}

QStringList ListEditor::entries() const
{
    QStringList out;
    for (int k = 0; k < m_list->count(); ++k) out << m_list->item(k)->text().trimmed();
    return out;
}

void ListEditor::setEntries(const QStringList &entries)
{
    if (m_list->viewport()->findChild<QLineEdit *>()) return;       // a row is open for typing
    if (entries == this->entries()) return;
    const int keep = m_list->currentRow();
    m_quiet = true;
    m_list->clear();
    for (const QString &e : entries) {
        auto *it = new QListWidgetItem(e);
        it->setFlags(it->flags() | Qt::ItemIsEditable);
        m_list->addItem(it);
    }
    if (keep >= 0 && keep < m_list->count()) m_list->setCurrentRow(keep);
    m_quiet = false;
    send(false);                    // a file can hold a list that the runtime would cut short: show it red, and tell no one
    updateButtons();
}

void ListEditor::mark(QListWidgetItem *item)
{
    const bool was = m_quiet;
    m_quiet = true;                 // setting the color is a change of the item, and would come back here
    const QString why = check(m_kind, item->text());
    item->setForeground(why.isEmpty() ? QBrush(Theme::colors().text) : QBrush(Theme::colors().error));
    item->setToolTip(why);
    m_quiet = was;
}

void ListEditor::edited(QListWidgetItem *item)
{
    if (m_quiet) return;
    mark(item);
    emit rowRenamed(m_list->row(item), item->text().trimmed());
    send();
}

// Tells the owner about the list only when every row is valid. Until then the owner keeps the last good value.
void ListEditor::send(bool tell)
{
    QString why;
    for (int k = 0; k < m_list->count(); ++k) {
        mark(m_list->item(k));
        if (why.isEmpty()) why = check(m_kind, m_list->item(k)->text());
    }
    const QStringList now = entries();
    if (why.isEmpty()) why = checkList(m_kind, now);
    m_valid = why.isEmpty();
    m_list->setStyleSheet(frame(!m_valid));
    m_list->setToolTip(why);            // the tooltip of the editor itself is the hint of the property
    if (m_valid && tell) emit valueChanged(now);
}

void ListEditor::updateButtons()
{
    const int r = m_list->currentRow();
    m_remove->setEnabled(r >= 0);
    m_up->setEnabled(r > 0);
    m_down->setEnabled(r >= 0 && r < m_list->count() - 1);
}
