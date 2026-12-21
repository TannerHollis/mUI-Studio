// SPDX-License-Identifier: GPL-3.0-only
#include "ui/PropertyGrid.h"

#include "core/TargetProfile.h"

#include <QApplication>
#include <QKeyEvent>
#include <QMenu>
#include <QSettings>
#include <algorithm>
#include <QCheckBox>
#include <QCompleter>
#include <QStringListModel>
#include <functional>
#include <QColorDialog>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QFileInfo>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QLabel>
#include <QRegularExpressionValidator>
#include <QSpinBox>
#include <QShortcut>
#include <QToolButton>
#include <QVBoxLayout>

#include "core/Commands.h"
#include "core/ScriptIntel.h"
#include "ui/ListEditor.h"
#include <QListWidget>
#include <QTimer>
#include "core/StyleRules.h"
#include "ui/Theme.h"

namespace {
const QString kTextRow = QStringLiteral("#text");
constexpr int kMinRowHeight = 22;
const char *const kCollapsedKey = "properties/collapsedGroups";
// A text box with a unit at its right end, such as "px". The unit is a label over the box, and the text keeps clear of it. A value in
// percent has no "px", so the label goes while the text ends with a percent sign.
class UnitEdit : public QLineEdit {
public:
    explicit UnitEdit(const QString &unit) : m_unit(new QLabel(unit, this))
    {
        m_unit->setObjectName("unitLabel");
        m_unit->setAttribute(Qt::WA_TransparentForMouseEvents);
        m_unit->setStyleSheet(QStringLiteral("QLabel { color: %1; background: transparent; }").arg(Theme::colors().textDim.name()));
        connect(this, &QLineEdit::textChanged, this, [this] { sync(); });
        setTextMargins(0, 0, m_unit->sizeHint().width() + 4, 0);
    }
    QLabel *unit() const { return m_unit; }
    // Shows or hides the unit for the text that is there now. Call it after setText() with the signals blocked.
    void sync() { m_unit->setVisible(!text().trimmed().endsWith(QLatin1Char('%'))); }

protected:
    void resizeEvent(QResizeEvent *e) override
    {
        QLineEdit::resizeEvent(e);
        const QSize s = m_unit->sizeHint();
        m_unit->setGeometry(width() - s.width() - 6, (height() - s.height()) / 2, s.width(), s.height());
    }

private:
    QLabel *m_unit;
};

// A number from 0 to 255 that also takes a percent: "50%" is 128. It shows the percent beside the number, as "120 (47%)".
class OpacitySpin : public QSpinBox {
public:
    OpacitySpin() { setRange(0, 255); setKeyboardTracking(false); }
    static int fromPercent(int p) { return (std::clamp(p, 0, 100) * 255 + 50) / 100; }
    static int toPercent(int v) { return (v * 100 + 127) / 255; }

protected:
    QString textFromValue(int v) const override { return QStringLiteral("%1  (%2%)").arg(v).arg(toPercent(v)); }
    int valueFromText(const QString &text) const override
    {
        static const QRegularExpression percent(QStringLiteral("^\\s*(\\d+)\\s*%\\s*$"));
        const auto m = percent.match(text);
        if (m.hasMatch()) return fromPercent(m.captured(1).toInt());
        return std::clamp(text.section(QLatin1Char('('), 0, 0).trimmed().toInt(), 0, 255);
    }
    QValidator::State validate(QString &text, int &) const override
    {
        static const QRegularExpression ok(QStringLiteral("^\\s*\\d{0,3}\\s*(%|\\(\\d{0,3}%?\\)?)?\\s*$|^\\s*\\d{1,3}\\s+\\(\\d{1,3}%\\)\\s*$"));
        return ok.match(text).hasMatch() ? QValidator::Acceptable : QValidator::Invalid;
    }
};

// The text of an element can have lines. Three lines tall, and it grows to six, so that a long text isn't one cramped line.
class LinesEdit : public QPlainTextEdit {
public:
    using QPlainTextEdit::QPlainTextEdit;
    QSize sizeHint() const override
    {
        const int line = fontMetrics().lineSpacing();
        return { 120, line * 3 + 2 * frameWidth() + 10 };
    }
    QSize minimumSizeHint() const override { return sizeHint(); }
};

constexpr int kRowIndent = 12;                // how far a row is in from its group header
constexpr int kHintRole = Qt::UserRole + 1;   // the hint on a row's label, without the line that says it is set
constexpr int kGroupName = Qt::UserRole;      // the group's name on its header item
}

PropertyGrid::PropertyGrid(Session *session, QWidget *parent) : QWidget(parent), m_session(session)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_title = new QLabel(this);
    m_title->setObjectName("propHelp");
    m_title->setStyleSheet("QLabel#propHelp { border-top: 0; border-bottom: 1px solid palette(mid); }");
    layout->addWidget(m_title);

    m_search = new QLineEdit(this);
    m_search->setObjectName("propertySearch");
    m_search->setClearButtonEnabled(true);
    m_search->setPlaceholderText(tr("Search properties"));
    m_search->setToolTip(tr("Shows only the rows whose name has this text. The name in the file counts too, such as border-color."));
    layout->addWidget(m_search);
    connect(m_search, &QLineEdit::textChanged, this, [this] { applyFilter(); });

    m_tree = new QTreeWidget(this);
    m_tree->setObjectName("propertyTree");
    m_tree->setColumnCount(2);
    m_tree->setHeaderHidden(true);
    // A group header sits at the left edge, and its rows are one step in from it. The step is in device-independent pixels, so it
    // grows with the scale factor. The headers have no branch of their own: the chevron is in their text.
    m_tree->setIndentation(kRowIndent);
    m_tree->setRootIsDecorated(false);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);      // only a group header can be the current item, and it shows the focus
    m_tree->setExpandsOnDoubleClick(false);                          // one click toggles a group, and two would toggle it back
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tree->installEventFilter(this);
    m_tree->setUniformRowHeights(false);
    m_tree->header()->setStretchLastSection(true);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Interactive);
    m_tree->setColumnWidth(0, 112);
    m_tree->setFocusPolicy(Qt::StrongFocus);
    // The theme pads every tree item. An editor fills its item, so the padding would cut the editor short.
    // A selected group header is a quiet band, not the solid bar that a selected list row gets: you click a header to open it, and a
    // loud bar reads as an error or as a choice that you made. The keyboard focus shows in the header's text.
    applyTreeStyle();
    layout->addWidget(m_tree, 1);

    m_help = new QLabel(this);
    m_help->setObjectName("propHelp");
    m_help->setWordWrap(true);
    m_help->setMinimumHeight(52);
    m_help->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    layout->addWidget(m_help);

    for (const QString &g : collapsedGroups()) m_collapsed.insert(g);
    connect(m_tree, &QTreeWidget::itemClicked, this, [](QTreeWidgetItem *item) {
        if (!item->parent()) item->setExpanded(!item->isExpanded());
    });
    connect(m_tree, &QTreeWidget::itemExpanded, this, &PropertyGrid::groupToggled);
    connect(m_tree, &QTreeWidget::itemCollapsed, this, &PropertyGrid::groupToggled);
    connect(m_tree, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        QMenu menu(this);
        QTreeWidgetItem *at = m_tree->itemAt(pos);
        if (at && at->data(0, kGroupName).toString() == QLatin1String("#also")) {
            menu.addAction(tr("Remove these from the file"), this, [this] { removeAlsoInFile(); });
            menu.addSeparator();
        }
        for (const Row &r : std::as_const(m_rows))
            if (r.item == at && r.reset) {
                QAction *a = menu.addAction(tr("Reset to default"), this, [this, def = r.def] { resetRow(def); });
                a->setEnabled(isSet(r.def));
                menu.addSeparator();
            }
        menu.addAction(tr("Collapse all"), this, [this] { setAllGroups(false); });
        menu.addAction(tr("Expand all"), this, [this] { setAllGroups(true); });
        menu.exec(m_tree->viewport()->mapToGlobal(pos));
    });
    connect(session, &Session::selectionChanged, this, &PropertyGrid::selectionChanged);
    connect(session->project(), &Project::changed, this, &PropertyGrid::rebuild);
    connect(session, &Session::structureChanged, this, &PropertyGrid::rebuild);
    connect(session, &Session::attrChanged, this, [this](Node *n, const QString &name) {
        // The tabs of the selected tab view are listed in its panel, so a change to a tab's title is a change there.
        if (m_session->selection().contains(n) || (n->parent && n->parent == m_session->selected() && name == QLatin1String("title"))) refreshValues();
    });
    connect(session, &Session::textChanged, this, [this] { refreshValues(); });
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
        for (const Row &r : std::as_const(m_rows))
            if (now && r.editor && (now == r.editor || r.editor->isAncestorOf(now))) { showHelp(&r.def); return; }
    });
    rebuild();
}

// A new font or style changes how tall an editor needs to be.
void PropertyGrid::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    if (e->type() == QEvent::FontChange || e->type() == QEvent::StyleChange) {
        applyTreeStyle();
        rebuild();
    }
}

void PropertyGrid::applyTreeStyle()
{
    const auto &c = Theme::colors();
    const QString css = QStringLiteral("QTreeWidget::item { padding: 0; } QTreeWidget::item:selected { background: %1; color: %2; }")
                            .arg(c.hover.name(), c.text.name());
    if (m_tree->styleSheet() != css) m_tree->setStyleSheet(css);
}

// The class names that the rules of the screen define.
QStringList PropertyGrid::classNames() const
{
    QStringList out;
    Document *doc = m_session->doc();
    if (!doc) return out;
    std::function<void(Node *)> walk = [&](Node *n) {
        if (n->isElement() && n->tag == QLatin1String("style"))
            for (const StyleRules::Rule &r : StyleRules::parse(n->text))
                if (r.selector.startsWith(QLatin1Char('.')) && !out.contains(r.selector.mid(1))) out << r.selector.mid(1);
        for (Node *c : n->children) walk(c);
    };
    walk(doc->root());
    out.sort();
    return out;
}

bool PropertyGrid::isSet(const PropDef &def) const
{
    Node *n = m_session->selected();
    if (!n) return false;
    if (def.name == kTextRow) return !n->text.isEmpty();
    if (def.type == PropType::Tabs) return false;
    for (const Node *e : m_session->selection())
        if (e->has(def.name)) return true;
    return n->has(def.name);
}

QString PropertyGrid::limitNote(const PropDef &def) const
{
    Node *n = m_session->selected();
    if (!n || !n->has(def.name)) return {};
    if (def.name == QLatin1String("id") && !n->attr(def.name).isEmpty()) {
        // Scripts find an element by its name, and the exported code uses it as an identifier, so each name is for one element.
        int same = 0;
        std::function<void(const Node *)> walk = [&](const Node *k) {
            if (k->isElement() && k->attr(QStringLiteral("id")) == n->attr(def.name)) ++same;
            for (const Node *c : k->children) walk(c);
        };
        if (m_session->doc()) walk(m_session->doc()->root());
        if (same > 1) return tr("Another element has this name. A script finds an element by its name, so give each one its own.");
    }
    const bool numeric = def.type == PropType::Integer || def.type == PropType::Opacity || def.type == PropType::Dimension;
    if (!numeric) return {};
    const QString text = n->attr(def.name).trimmed();
    if (text.endsWith('%')) return {};
    bool ok = false;
    const qlonglong v = text.toLongLong(&ok);
    if (!ok) return {};
    const int lo = def.type == PropType::Opacity ? 0 : def.min, hi = def.type == PropType::Opacity ? 255 : def.max;
    if (v < lo || v > hi)
        return tr("The file says %1. The runtime limits it to %2.").arg(v).arg(std::clamp<qlonglong>(v, lo, hi));
    if ((def.name == QLatin1String("w") || def.name == QLatin1String("h")) && v < 0)
        return tr("A negative size leaves nothing to draw.");
    return {};
}

QString PropertyGrid::current(const PropDef &def) const
{
    Node *n = m_session->selected();
    if (!n) return {};
    if (def.name == kTextRow) return n->text;
    if (n->has(def.name)) return n->attr(def.name);
    // A default can be another attribute: a slider's value starts at its minimum.
    bool number = false;
    def.fallback.toInt(&number);
    if (!number && !def.fallback.isEmpty() && def.fallback != QLatin1String("true") && def.fallback != QLatin1String("false")) {
        if (n->has(def.fallback)) return n->attr(def.fallback);
        if (const PropDef *other = Schema::property(n->tag, def.fallback)) return other->fallback;
    }
    return def.fallback;
}

void PropertyGrid::write(const PropDef &def, const std::optional<QString> &value)
{
    Node *n = m_session->selected();
    if (!n || m_updating) return;
    Document *doc = m_session->doc();
    if (def.name == kTextRow) { doc->undo()->push(new SetTextCommand(doc, n, value.value_or(QString()))); return; }
    // Every selected element gets the value, as one undo step. The rows are the ones that all of them have.
    const QList<Node *> set = m_session->selection();
    const QString text = QObject::tr("Change %1").arg(def.label);
    if (set.size() > 1) doc->undo()->beginMacro(set.size() > 1 ? QObject::tr("Change %1 of %2 elements").arg(def.label).arg(set.size()) : text);
    for (Node *e : set) Edit::setAttr(doc, e, def.name, value, text);
    if (set.size() > 1) doc->undo()->endMacro();
}

void PropertyGrid::resetRow(const PropDef &def)
{
    if (isSet(def)) write(def, std::nullopt);
}

void PropertyGrid::removeAlsoInFile()
{
    Node *n = m_session->selected();
    if (!n || m_alsoInFile.isEmpty()) return;
    Document *doc = m_session->doc();
    doc->undo()->beginMacro(tr("Remove %1 from the file").arg(m_alsoInFile.join(QStringLiteral(", "))));
    for (const QString &a : std::as_const(m_alsoInFile)) Edit::setAttr(doc, n, a, std::nullopt, {});
    doc->undo()->endMacro();
}

void PropertyGrid::showHelp(const PropDef *def)
{
    if (!def) { m_help->clear(); return; }
    m_help->setText(QStringLiteral("<b>%1</b><br>%2").arg(def->label.toHtmlEscaped(), def->help.toHtmlEscaped()));
}

namespace {

// Completes the word at the end of a list of words separated by spaces, such as the class names of an element.
class WordCompleter : public QCompleter {
public:
    explicit WordCompleter(QLineEdit *edit) : QCompleter(edit), m_edit(edit)
    {
        setModel(new QStringListModel(this));
        setWidget(edit);
        setCaseSensitivity(Qt::CaseSensitive);
        setCompletionMode(QCompleter::PopupCompletion);
    }
    void setWords(const QStringList &w) { static_cast<QStringListModel *>(model())->setStringList(w); }
    QStringList splitPath(const QString &path) const override
    {
        return { path.mid(path.lastIndexOf(QLatin1Char(' ')) + 1) };
    }
    QString pathFromIndex(const QModelIndex &index) const override
    {
        const QString text = m_edit->text();
        return text.left(text.lastIndexOf(QLatin1Char(' ')) + 1) + index.data().toString();
    }

private:
    QLineEdit *m_edit;
};

}  // namespace

QWidget *PropertyGrid::makeEditor(Row &row)
{
    const PropDef def = row.def;
    QWidget *host = nullptr;

    switch (def.type) {
    case PropType::Integer:
    case PropType::Opacity: {
        QSpinBox *s = def.type == PropType::Opacity ? new OpacitySpin : new QSpinBox;
        if (def.type != PropType::Opacity) s->setRange(def.min, def.max);
        // Pixels are said so: a number in a box with no unit could be anything.
        static const QStringList pixels = { "radius", "border", "shadow", "gap", "padding", "margin" };
        if (pixels.contains(def.name)) s->setSuffix(QStringLiteral(" px"));
        if (def.name == QLatin1String("capacity")) s->setSuffix(tr(" characters"));
        connect(s, &QSpinBox::valueChanged, this, [this, def](int v) { write(def, QString::number(v)); });
        row.refresh = [this, s, def] {
            QSignalBlocker b(s);
            if (!s->hasFocus()) s->setValue(current(def).toInt());
        };
        host = s;
        break;
    }
    case PropType::Boolean: {
        auto *c = new QCheckBox;
        connect(c, &QCheckBox::toggled, this, [this, def](bool on) {
            if (on) write(def, QStringLiteral("true"));
            else write(def, def.fallback == QLatin1String("true") ? std::optional<QString>("false") : std::nullopt);
        });
        row.refresh = [this, c, def] {
            QSignalBlocker b(c);
            c->setChecked(current(def) == QLatin1String("true"));
        };
        host = c;
        break;
    }
    case PropType::Choice: {
        auto *c = new QComboBox;
        // A choice with no default has an empty choice that says what it means, such as "(from container)".
        if (!def.noValue.isEmpty()) c->addItem(def.noValue, QString());
        for (const QString &ch : def.choices) c->addItem(ch, ch);
        connect(c, &QComboBox::activated, this, [this, c, def](int i) {
            const QString v = c->itemData(i).toString();
            write(def, v == def.fallback ? std::nullopt : std::optional<QString>(v));
        });
        row.refresh = [this, c, def] {
            QSignalBlocker b(c);
            c->setCurrentIndex(c->findData(current(def)));
        };
        host = c;
        break;
    }
    case PropType::Color: {
        host = new QWidget;
        auto *l = new QHBoxLayout(host);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(4);
        auto *swatch = new QToolButton;
        swatch->setFixedSize(20, 20);
        auto *edit = new QLineEdit;
        edit->setPlaceholderText(tr("(from style)"));
        l->addWidget(edit, 1);       // the text starts where it does in the other editors, and the swatch is at the end
        l->addWidget(swatch);
        // Text that isn't a color stays in the box, with a red border and a hint, until you fix it or clear it.
        // The element keeps its last good value meanwhile.
        // A panel can have the background "none", which draws no box, and this is how a group is made.
        auto isNone = [this, def](const QString &v) {
            if (def.name != QLatin1String("bg") || v != QLatin1String("none")) return false;
            for (const Node *n : m_session->selection()) if (n->tag != QLatin1String("panel")) return false;
            return true;
        };
        connect(edit, &QLineEdit::textEdited, this, [this, def, edit, isNone](const QString &t) {
            const QString v = t.trimmed();
            const bool bad = !v.isEmpty() && !QColor::isValidColorName(v) && !isNone(v);
            edit->setProperty("invalid", bad);
            edit->setStyleSheet(bad ? QStringLiteral("QLineEdit { border: 1px solid #d9534f; }") : QString());
            edit->setToolTip(bad ? tr("“%1” isn't a color. Use a name such as red, or #rrggbb.").arg(v) : QString());
            if (v.isEmpty()) write(def, std::nullopt);
            else if (!bad) write(def, v);
        });
        connect(swatch, &QToolButton::clicked, this, [this, def] {
            const QColor start = QColor::isValidColorName(current(def)) ? QColor(current(def)) : QColor("#336699");
            const QColor c = QColorDialog::getColor(start, this, tr("Choose a color"));
            if (c.isValid()) write(def, c.name());
        });
        row.refresh = [this, def, swatch, edit] {
            const QString v = current(def);
            QSignalBlocker b(edit);
            if (!edit->hasFocus() && !edit->property("invalid").toBool()) edit->setText(v);
            const QColor c = QColor::isValidColorName(v) ? QColor(v) : QColor();           // "none" has no color, and the swatch is dashed
            swatch->setStyleSheet(c.isValid() ? QStringLiteral("QToolButton { background: %1; border: 1px solid %2; }")
                                                    .arg(c.name(), Theme::colors().border.name())
                                              : QStringLiteral("QToolButton { background: transparent; border: 1px dashed %1; }")
                                                    .arg(Theme::colors().textDim.name()));
        };
        break;
    }
    case PropType::Font:
    case PropType::Image: {
        // A fixed list: the project's fonts or images, and (none). A name that the project doesn't have stays in the list, marked, so
        // that a file you opened with a name that isn't there shows what it says and doesn't lose it.
        auto *c = new QComboBox;
        const bool font = def.type == PropType::Font;
        auto fill = [this, c, def, font] {
            QSignalBlocker b(c);
            const QString now = isSet(def) ? current(def) : QString();
            c->clear();
            c->addItem(font ? tr("(default font)") : tr("(none)"), QString());
            bool found = now.isEmpty();
            for (const Resource &r : m_session->project()->resources)
                if (r.kind == (font ? Resource::Kind::Font : Resource::Kind::Image)) {
                    c->addItem(r.name, r.name);
                    found = found || r.name == now;
                }
            if (!found) c->addItem(tr("%1 (not in the project)").arg(now), now);
            c->setCurrentIndex(std::max(0, c->findData(now)));
        };
        connect(c, &QComboBox::activated, this, [this, c, def](int i) {
            const QString v = c->itemData(i).toString();
            write(def, v.isEmpty() ? std::nullopt : std::optional<QString>(v));
        });
        row.refresh = [fill, c] { if (!c->view()->isVisible()) fill(); };
        host = c;
        break;
    }
    case PropType::Tracks:
    case PropType::Buttons:
    case PropType::Items: {
        // A list that you edit row by row. The attribute is the rows joined with commas (| for items), as the runtime reads it. A row that isn't
        // valid is red and the attribute keeps its last good value.
        const auto kind = def.type == PropType::Tracks ? ListEditor::Kind::Tracks
                        : def.type == PropType::Items ? ListEditor::Kind::Items : ListEditor::Kind::Buttons;
        auto *e = new ListEditor(kind);
        connect(e, &ListEditor::valueChanged, this, [this, def, kind](const QStringList &l) {
            write(def, l.isEmpty() ? std::nullopt : std::optional<QString>(ListEditor::join(kind, l)));
        });
        row.refresh = [this, e, def, kind] { e->setEntries(ListEditor::split(kind, current(def))); };
        host = e;
        break;
    }
    case PropType::Tabs: {
        // The tabs are the children of the tab view. The list shows their titles, and adding, removing, and moving a row does the same
        // to the tab, as one undo step. The change waits until this click is over, because it rebuilds the panel.
        auto *e = new ListEditor(ListEditor::Kind::Titles);
        auto tabView = [this]() -> Node * { return m_session->selected(); };
        auto tabs = [](Node *tv) { QList<Node *> out; for (Node *k : tv->children) if (k->isElement() && k->tag == QLatin1String("tab")) out << k; return out; };
        const quint64 uid = m_session->selected() ? m_session->selected()->uid : 0;
        auto later = [this, uid, tabs](const std::function<void(Document *, Node *, QList<Node *>)> &fn) {
            QTimer::singleShot(0, this, [this, uid, tabs, fn] {
                Document *doc = m_session->doc();
                Node *tv = doc ? doc->find(uid) : nullptr;
                if (tv) fn(doc, tv, tabs(tv));
            });
        };
        connect(e, &ListEditor::rowAdded, this, [later](int at) {
            later([at](Document *doc, Node *tv, QList<Node *> t) {
                const int index = at < t.size() ? int(tv->children.indexOf(t[at])) : -1;
                doc->undo()->beginMacro(QObject::tr("Add tab"));
                if (Node *n = Edit::add(doc, tv, QStringLiteral("tab"), QPoint(), index))
                    Edit::setAttr(doc, n, QStringLiteral("title"), QObject::tr("Tab %1").arg(t.size() + 1), QObject::tr("Add tab"));
                doc->undo()->endMacro();
            });
        });
        connect(e, &ListEditor::rowRemoved, this, [later](int at) {
            later([at](Document *doc, Node *, QList<Node *> t) { if (at < t.size()) Edit::remove(doc, { t[at] }); });
        });
        connect(e, &ListEditor::rowMoved, this, [later](int from, int to) {
            later([from, to](Document *doc, Node *, QList<Node *> t) { if (from < t.size()) Edit::restackStep(doc, { t[from] }, to > from ? 1 : -1); });
        });
        connect(e, &ListEditor::rowRenamed, this, [this, later](int at, const QString &text) {
            later([at, text](Document *doc, Node *, QList<Node *> t) {
                if (at < t.size() && t[at]->attr(QStringLiteral("title")) != text)
                    Edit::setAttr(doc, t[at], QStringLiteral("title"), text, QObject::tr("Rename tab"));
            });
        });
        row.refresh = [this, e, tabs, tabView] {
            Node *tv = tabView();
            QStringList titles;
            if (tv) for (Node *k : tabs(tv)) titles << k->attr(QStringLiteral("title"), QStringLiteral("Tab"));
            e->setEntries(titles);
        };
        host = e;
        break;
    }
    case PropType::Screen: {
        // The screens of the project, by name. A name that isn't one stays in the list, marked, like a font that isn't there.
        auto *c = new QComboBox;
        auto fill = [this, c, def] {
            QSignalBlocker b(c);
            const QString now = isSet(def) ? current(def) : QString();
            c->clear();
            c->addItem(tr("(none)"), QString());
            bool found = now.isEmpty();
            for (const QString &s : m_session->project()->screens) {
                const QString &name = s;
                c->addItem(name, name);
                found = found || name == now;
            }
            if (!found) c->addItem(tr("%1 (no such screen)").arg(now), now);
            c->setCurrentIndex(std::max(0, c->findData(now)));
        };
        connect(c, &QComboBox::activated, this, [this, c, def](int i) {
            const QString v = c->itemData(i).toString();
            write(def, v.isEmpty() ? std::nullopt : std::optional<QString>(v));
        });
        row.refresh = [fill, c] { if (!c->view()->isVisible()) fill(); };
        host = c;
        break;
    }
    case PropType::Handler: {
        // Editable, so that you can name a function that you haven't written yet. The list holds the functions that the script has.
        auto *c = new QComboBox;
        c->setEditable(true);
        c->setInsertPolicy(QComboBox::NoInsert);
        c->lineEdit()->setPlaceholderText(tr("function name"));
        connect(c, &QComboBox::editTextChanged, this, [this, def](const QString &t) {
            write(def, t.isEmpty() ? std::nullopt : std::optional<QString>(t.trimmed()));
        });
        connect(c, &QComboBox::activated, this, [this, c, def](int i) {
            const QString v = c->itemData(i).toString();
            write(def, v.isEmpty() ? std::nullopt : std::optional<QString>(v));
        });
        row.refresh = [this, c, def] {
            QSignalBlocker b(c);
            if (c->view()->isVisible() || c->lineEdit()->hasFocus()) return;
            QString script;
            std::function<void(const Node *)> find = [&](const Node *n) {
                if (n->isElement() && n->tag == QLatin1String("script")) script = n->text;
                for (const Node *k : n->children) find(k);
            };
            find(m_session->doc()->root());
            c->clear();
            c->addItem(tr("(none)"), QString());
            for (const QString &f : ScriptIntel::functionNames(script)) c->addItem(f, f);
            c->setEditText(isSet(def) ? current(def) : QString());
        };
        host = c;
        break;
    }
    default: {  // text, dimension
        if (def.name == kTextRow) {
            auto *e = new LinesEdit;
            e->setTabChangesFocus(true);
            connect(e, &QPlainTextEdit::textChanged, this, [this, def, e] { write(def, std::optional<QString>(e->toPlainText())); });
            row.refresh = [this, e, def] {
                QSignalBlocker b(e);
                if (!e->hasFocus() && e->toPlainText() != current(def)) e->setPlainText(current(def));
            };
            host = e;
            break;
        }
        const bool pixelsOrPercent = def.type == PropType::Dimension && def.name != kTextRow;
        QLineEdit *e = pixelsOrPercent ? new UnitEdit(QStringLiteral("px")) : new QLineEdit;
        if (def.type == PropType::Dimension) {
            e->setValidator(new QRegularExpressionValidator(QRegularExpression("^-?\\d{0,5}%?$"), e));
            e->setPlaceholderText(def.fallback.isEmpty() ? tr("(auto)") : def.fallback);
        }
        WordCompleter *classes = nullptr;
        if (def.name == QLatin1String("class")) {
            classes = new WordCompleter(e);
            e->setCompleter(classes);
            e->setPlaceholderText(tr("class names"));
        }
        connect(e, &QLineEdit::textEdited, this, [this, def](const QString &t) {
            write(def, t.isEmpty() && def.name != kTextRow ? std::nullopt : std::optional<QString>(t));
        });
        row.refresh = [this, e, def, classes] {
            QSignalBlocker b(e);
            if (classes) classes->setWords(classNames());
            if (!e->hasFocus()) e->setText(isSet(def) ? current(def) : QString());
            if (auto *u = dynamic_cast<UnitEdit *>(e)) u->sync();
        };
        host = e;
    }
    }
    return host;
}

void PropertyGrid::addRow(QTreeWidgetItem *category, const PropDef &def)
{
    Row row;
    row.def = def;
    row.item = new QTreeWidgetItem(category, { def.label });
    row.item->setFlags(Qt::ItemIsEnabled);
    row.editor = makeEditor(row);
    QWidget *cell = new QWidget;
    auto *l = new QHBoxLayout(cell);
    l->setContentsMargins(0, 1, 6, 1);
    l->addWidget(row.editor, 1);
    // A value that the file sets has a button that takes it out, so the default applies again. The room stays when it is hidden, so the
    // editors don't change width.
    if (def.name != kTextRow && def.name != QLatin1String("id") && def.type != PropType::Tabs) {
        row.reset = new QToolButton;
        row.reset->setObjectName("propReset");
        row.reset->setText(QStringLiteral("\u21BA"));
        row.reset->setAutoRaise(true);
        row.reset->setFocusPolicy(Qt::NoFocus);
        row.reset->setToolTip(tr("Reset to the default: take %1 out of the file.").arg(def.label));
        QSizePolicy sp = row.reset->sizePolicy();
        sp.setRetainSizeWhenHidden(true);
        row.reset->setSizePolicy(sp);
        row.reset->hide();
        connect(row.reset, &QToolButton::clicked, this, [this, def] { resetRow(def); });
        // Ctrl+Backspace in the editor does the same, for the keyboard.
        auto *sc = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Backspace), row.editor);
        sc->setContext(Qt::WidgetWithChildrenShortcut);
        connect(sc, &QShortcut::activated, this, [this, def] { resetRow(def); });
        l->addWidget(row.reset);
    }
    // The row is as tall as its editor needs for the font and the style's padding. A fixed height cut the
    // bottom off the text boxes, and it did so more when the font was larger.
    row.editor->setContextMenuPolicy(Qt::DefaultContextMenu);
    m_tree->setItemWidget(row.item, 1, cell);
    // The same hint on the label and on the editor, with the default and the range when there are any.
    {
        QString tip = QStringLiteral("<b>%1</b>").arg(def.label.toHtmlEscaped());
        if (!def.help.isEmpty()) tip += QStringLiteral("<br>%1").arg(def.help.toHtmlEscaped());
        if (def.type == PropType::Integer || def.type == PropType::Opacity)
            tip += QStringLiteral("<br>") + tr("Range %1 to %2.").arg(def.type == PropType::Opacity ? 0 : def.min).arg(def.type == PropType::Opacity ? 255 : def.max);
        if (!def.fallback.isEmpty()) tip += QStringLiteral("<br>") + tr("Default: %1.").arg(def.fallback.toHtmlEscaped());
        // What an element inside a container gets from it. The runtime's style, opacity, hidden, and disabled all reach the children.
        const Node *sel = m_session->selected();
        const TagDef *tagDef = sel ? Schema::find(sel->tag) : nullptr;
        if (tagDef && tagDef->container) {
            static const QStringList style = { "bg", "color", "font", "radius", "border", "border-color" };
            if (style.contains(def.name)) tip += QStringLiteral("<br><i>") + tr("Elements inside it use this unless they set their own.") + QStringLiteral("</i>");
            else if (def.name == QLatin1String("opacity")) tip += QStringLiteral("<br><i>") + tr("Everything inside it fades with it.") + QStringLiteral("</i>");
            else if (def.name == QLatin1String("hidden")) tip += QStringLiteral("<br><i>") + tr("Everything inside it is hidden too.") + QStringLiteral("</i>");
            else if (def.name == QLatin1String("disabled")) tip += QStringLiteral("<br><i>") + tr("Everything inside it is disabled too.") + QStringLiteral("</i>");
        }
        row.item->setData(0, kHintRole, tip);
        row.item->setToolTip(0, tip);
        row.editor->setToolTip(tip);
    }
    if (qobject_cast<QSpinBox *>(row.editor) || qobject_cast<QComboBox *>(row.editor)) {
        row.editor->setFocusPolicy(Qt::StrongFocus);       // a wheel turn over it scrolls the panel unless it has the focus
        row.editor->installEventFilter(this);
    }
    row.editor->ensurePolished();       // in the tree, where its style sheet applies, so the size hint is the real one
    row.editor->ensurePolished();
    for (QWidget *w : row.editor->findChildren<QWidget *>()) w->ensurePolished();      // a color's box is a child, and its hint counts too
    int need = std::max({ kMinRowHeight, row.editor->sizeHint().height(), row.editor->minimumSizeHint().height() });
    if (!qobject_cast<ListEditor *>(row.editor))
        for (QLineEdit *w : row.editor->findChildren<QLineEdit *>(QString(), Qt::FindDirectChildrenOnly))      // the box in a color
            need = std::max({ need, w->sizeHint().height(), w->minimumSizeHint().height() });
    const int height = need + l->contentsMargins().top() + l->contentsMargins().bottom();
    row.item->setSizeHint(0, QSize(0, height));
    row.item->setSizeHint(1, QSize(0, height));
    m_rows.append(row);
}

void PropertyGrid::collapseGroupsForThisRun(const QStringList &names)
{
    m_collapsed = QSet<QString>(names.begin(), names.end());
    rebuild();
}

// The widgets of an editor that take the focus, in the order that Tab visits them.
QList<QWidget *> PropertyGrid::focusParts(QWidget *editor)
{
    if (qobject_cast<QSpinBox *>(editor) || qobject_cast<QComboBox *>(editor) || qobject_cast<QCheckBox *>(editor) || qobject_cast<QLineEdit *>(editor) ||
        qobject_cast<QPlainTextEdit *>(editor))
        return { editor };
    QList<QWidget *> out;                        // a color: the swatch, then the box
    for (QObject *o : editor->children())
        if (auto *w = qobject_cast<QWidget *>(o)) out << w;
    return out;
}

QStringList PropertyGrid::collapsedGroups()
{
    return QSettings().value(kCollapsedKey).toStringList();
}

// The chevron shows the state, and a closed group shows how many of its values you have set, so a change
// doesn't hide in it.
void PropertyGrid::updateHeader(QTreeWidgetItem *category)
{
    if (category->data(0, kGroupName).toString() == QLatin1String("#also")) return;        // the line at the end isn't a group
    int set = 0;
    for (const Row &r : std::as_const(m_rows))
        if (r.item->parent() == category && isSet(r.def)) ++set;
    const QString name = category->data(0, kGroupName).toString();
    const bool open = category->isExpanded();
    category->setText(0, QStringLiteral("%1 %2").arg(open ? QStringLiteral("\u25BE") : QStringLiteral("\u25B8"), name.toUpper()) +
                             (!open && set > 0 ? QStringLiteral("  (%1)").arg(set) : QString()));
    category->setToolTip(0, open ? tr("Click to close the group.") : tr("Click to open the group. %n value(s) set.", nullptr, set));
}

void PropertyGrid::groupToggled(QTreeWidgetItem *item)
{
    if (item->parent()) return;
    const QString name = item->data(0, kGroupName).toString();
    if (!m_updating) {
        if (item->isExpanded()) m_collapsed.remove(name);
        else m_collapsed.insert(name);
        QSettings().setValue(kCollapsedKey, QStringList(m_collapsed.begin(), m_collapsed.end()));
    }
    updateHeader(item);
}

void PropertyGrid::setAllGroups(bool open)
{
    for (int k = 0; k < m_tree->topLevelItemCount(); ++k) m_tree->topLevelItem(k)->setExpanded(open);
}

// Space and Enter toggle the group that has the focus, Right opens it, and Left closes it.
bool PropertyGrid::eventFilter(QObject *watched, QEvent *e)
{
    if (e->type() == QEvent::Wheel) {
        auto *w = qobject_cast<QWidget *>(watched);
        QWidget *focus = QApplication::focusWidget();
        if (w && w != m_tree && focus != w && !w->isAncestorOf(focus)) {
            e->ignore();
            return true;        // not ours: the event goes on to the panel, which scrolls
        }
    }
    if (watched == m_tree && e->type() == QEvent::KeyPress) {
        QTreeWidgetItem *item = m_tree->currentItem();
        if (item && !item->parent()) {
            switch (static_cast<QKeyEvent *>(e)->key()) {
            case Qt::Key_Space:
            case Qt::Key_Return:
            case Qt::Key_Enter: item->setExpanded(!item->isExpanded()); return true;
            case Qt::Key_Right: item->setExpanded(true); return true;
            case Qt::Key_Left: item->setExpanded(false); return true;
            default: break;
            }
        }
    }
    return QWidget::eventFilter(watched, e);
}

// Another element of the same kind has the same rows, so only the values change. The panel keeps its scroll position and
// its focus.
QString PropertyGrid::shapeOfSelection() const
{
    const QList<Node *> set = m_session->selection();
    if (set.isEmpty()) return {};
    QString shape = set[0]->tag + QLatin1Char('/') + (set[0]->parent ? set[0]->parent->tag : QString());
    if (set.size() > 1) {
        // The rows are the ones that every element has, so the set of tags decides them, and not the order.
        QStringList kinds;
        for (const Node *n : set) kinds << n->tag + QLatin1Char('/') + (n->parent ? n->parent->tag : QString());
        kinds.removeDuplicates();
        kinds.sort();
        shape += QStringLiteral("+") + kinds.join(QLatin1Char(','));
    }
    return shape;
}

bool PropertyGrid::isMixed(const PropDef &def) const
{
    const QList<Node *> set = m_session->selection();
    if (set.size() < 2 || def.name == kTextRow) return false;
    for (const Node *n : set)
        if (n->has(def.name) != set[0]->has(def.name) || n->attr(def.name) != set[0]->attr(def.name)) return true;
    return false;
}

void PropertyGrid::selectionChanged()
{
    Node *n = m_session->selected();
    const QString shape = shapeOfSelection();
    if (n && shape == m_shape && !m_rows.isEmpty()) {
        refreshValues();
        showHelp(nullptr);
        return;
    }
    rebuild();
}

void PropertyGrid::rebuild()
{
    m_updating = true;
    m_shape = shapeOfSelection();
    m_tree->clear();
    m_rows.clear();
    Node *n = m_session->selected();
    if (!n) {
        m_title->setText(tr("No selection"));
        m_help->setText(tr("Select an element on the design surface or in the outline to edit it."));
        m_updating = false;
        return;
    }
    const TagDef *tag = Schema::find(n->tag);
    const QString id = n->attr("id");
    m_title->setText(headerText(n));

    QList<PropDef> props = Schema::propertiesFor(n->tag, n->parent ? n->parent->tag : QString());
    if (tag && tag->hasText) {
        PropDef t;
        t.name = kTextRow;
        t.label = tag->textLabel;
        t.type = PropType::Text;
        t.category = "Text";
        t.help = tr("The text inside the element.");
        props.prepend(t);
    }
    if (n->tag == "mui") {      // the root has no position, size or events of its own
        props.removeIf([](const PropDef &p) {
            return p.category == "Layout" || p.category == "Events" || p.name == "id" || p.name == "class" || p.name == "hidden" ||
                   p.name == "disabled" || p.name == "opacity";
        });
    }
    // Rows for what the board's target leaves out are not shown, and what the file holds for them stays.
    if (m_session->project())
        props.removeIf([&](const PropDef &p) { return !Targets::attributeAllowed(m_session->project()->target, p.name, m_session->project()->noFloat); });
    // Rows for what the runtime doesn't use for this element are left out. A value that the file holds for one stays in the file, and
    // a quiet line at the end says so.
    QStringList alsoInFile;
    const QList<Node *> set = m_session->selection();
    if (set.size() > 1) {
        // A set shows the rows that every element has, and nothing for what is only in the file or only one element's own.
        props.removeIf([&](const PropDef &p) {
            if (p.name == kTextRow || p.name == QLatin1String("id") || p.type == PropType::Tabs) return true;
            for (const Node *o : set) {
                if (Schema::notUsedBy(o->tag).contains(p.name)) return true;
                bool found = false;
                for (const PropDef &q : Schema::propertiesFor(o->tag, o->parent ? o->parent->tag : QString())) found = found || q.name == p.name;
                if (!found) return true;
            }
            return false;
        });
    } else {
        const QStringList unused = Schema::notUsedBy(n->tag);
        props.removeIf([&](const PropDef &p) {
            if (!unused.contains(p.name)) return false;
            if (n->has(p.name)) alsoInFile << p.name;
            return true;
        });
    }
    for (const QString &cat : Schema::categories()) {
        QTreeWidgetItem *parent = nullptr;
        for (const PropDef &p : props) {
            if (p.category != cat) continue;
            if (!parent) {
                parent = new QTreeWidgetItem(m_tree, { cat.toUpper() });
                parent->setData(0, kGroupName, cat);
                QFont f = parent->font(0);
                f.setPointSizeF(8);
                f.setBold(true);
                parent->setFont(0, f);
                parent->setFirstColumnSpanned(true);
                parent->setForeground(0, Theme::colors().textDim);
                parent->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            }
            addRow(parent, p);
        }
        if (parent) parent->setExpanded(!m_collapsed.contains(cat));
    }
    m_alsoInFile = alsoInFile;
    if (!alsoInFile.isEmpty()) {
        auto *note = new QTreeWidgetItem(m_tree, { tr("Also set in the file: %1").arg(alsoInFile.join(QStringLiteral(", "))) });
        note->setFirstColumnSpanned(true);
        note->setFlags(Qt::ItemIsEnabled);
        note->setForeground(0, Theme::colors().textDim);
        note->setData(0, kGroupName, QStringLiteral("#also"));
        note->setToolTip(0, tr("The runtime doesn't use these for a %1, so the panel doesn't offer them. They stay in the file. Right-click this line to remove them.").arg(n->tag));
    }
    m_updating = false;
    // The Tab key goes down the panel in the order of the rows: the groups, then each row's editor.
    QWidget *previous = m_tree;
    for (const Row &r : std::as_const(m_rows)) {
        for (QWidget *w : focusParts(r.editor)) {
            QWidget::setTabOrder(previous, w);
            previous = w;
        }
    }
    refreshValues();
    applyFilter();
    showHelp(nullptr);
}

// The name of the element, and then its type. An element with no name shows its type once.
QString PropertyGrid::headerText(const Node *n) const
{
    const TagDef *tag = Schema::find(n->tag);
    const QString type = n->tag == QLatin1String("mui") ? QStringLiteral("mUI") : tag ? tag->title : n->tag, id = n->attr("id");
    if (const int count = int(m_session->selection().size()); count > 1)
        return QStringLiteral("<b>%1</b>  <span>%2</span>").arg(tr("%1 selected").arg(count), tr("the first is %1").arg((id.isEmpty() ? type : id).toHtmlEscaped()));
    if (id.isEmpty()) return QStringLiteral("<b>%1</b>").arg(type.toHtmlEscaped());
    return QStringLiteral("<b>%1</b>  <span>%2</span>").arg(id.toHtmlEscaped(), type.toHtmlEscaped());
}

void PropertyGrid::applyFilter()
{
    const QString q = m_search ? m_search->text().trimmed() : QString();
    const bool was = m_updating;
    m_updating = true;          // opening a group to show a match isn't a choice to keep
    for (int k = 0; k < m_tree->topLevelItemCount(); ++k) {
        QTreeWidgetItem *g = m_tree->topLevelItem(k);
        if (g->data(0, kGroupName).toString() == QLatin1String("#also")) { g->setHidden(!q.isEmpty()); continue; }
        int shown = 0;
        for (const Row &r : std::as_const(m_rows)) {
            if (r.item->parent() != g) continue;
            const bool match = q.isEmpty() || r.def.label.contains(q, Qt::CaseInsensitive) || r.def.name.contains(q, Qt::CaseInsensitive);
            r.item->setHidden(!match);
            shown += match;
        }
        g->setHidden(!q.isEmpty() && shown == 0);
        g->setExpanded(q.isEmpty() ? !m_collapsed.contains(g->data(0, kGroupName).toString()) : true);
        updateHeader(g);
    }
    m_updating = was;
}

void PropertyGrid::showMixed(Row &row, bool mixed)
{
    QWidget *e = row.editor;
    if (!e || qobject_cast<ListEditor *>(e)) return;               // a list shows its rows, and the label says "(mixed)"
    if (!mixed && !e->property("mixedShown").toBool()) return;
    const QString word = tr("(mixed)");
    if (auto *s = qobject_cast<QSpinBox *>(e)) {
        if (s->hasFocus()) return;
        QLineEdit *le = s->findChild<QLineEdit *>();
        QSignalBlocker b(s);
        if (mixed) {
            le->clear();
            le->setPlaceholderText(word);
        } else if (e->property("mixedShown").toBool()) {
            le->setPlaceholderText(QString());
            const int v = s->value();                       // moving the value makes the box write its text again
            s->setValue(v == s->minimum() ? s->maximum() : s->minimum());
            s->setValue(v);
        }
    } else if (auto *c = qobject_cast<QComboBox *>(e)) {
        QSignalBlocker b(c);
        if (c->isEditable()) {
            if (mixed) c->lineEdit()->clear();
            c->lineEdit()->setPlaceholderText(mixed ? word : tr("function name"));
        } else if (mixed) {
            c->setPlaceholderText(word);
            c->setCurrentIndex(-1);
        } else if (e->property("mixedShown").toBool()) {
            c->setPlaceholderText(QString());
        }
    } else if (auto *k = qobject_cast<QCheckBox *>(e)) {
        QSignalBlocker b(k);
        k->setTristate(mixed);
        if (mixed) k->setCheckState(Qt::PartiallyChecked);
    } else {
        // A color has a swatch that shows the color of the first, so it shows none.
        if (mixed)
            for (QToolButton *sw : e->findChildren<QToolButton *>())
                sw->setStyleSheet(QStringLiteral("QToolButton { background: transparent; border: 1px dashed %1; }").arg(Theme::colors().textDim.name()));
        for (QLineEdit *le : e->findChildren<QLineEdit *>()) {
            if (le->hasFocus()) continue;
            if (!le->property("plain").isValid()) le->setProperty("plain", le->placeholderText());
            QSignalBlocker b(le);
            if (mixed) le->clear();
            le->setPlaceholderText(mixed ? word : le->property("plain").toString());
        }
        if (auto *le = qobject_cast<QLineEdit *>(e)) {
            if (le->hasFocus()) return;
            if (!le->property("plain").isValid()) le->setProperty("plain", le->placeholderText());
            QSignalBlocker b(le);
            if (mixed) le->clear();
            le->setPlaceholderText(mixed ? word : le->property("plain").toString());
        }
    }
    e->setProperty("mixedShown", mixed);
}

void PropertyGrid::refreshValues()
{
    const bool was = m_updating;
    m_updating = true;
    for (Row &r : m_rows) {
        if (r.refresh) r.refresh();
        // A row whose value differs between the selected elements says so. The editor is blank, and says "(mixed)".
        const bool mixed = isMixed(r.def);
        showMixed(r, mixed);
        r.item->setText(0, mixed ? tr("%1  (mixed)").arg(r.def.label) : r.def.label);
        QFont f = r.item->font(0);
        f.setBold(isSet(r.def));
        r.item->setFont(0, f);
        // Bold means that the file sets the value. The tooltip on the label says so, because nothing else does.
        const QString hint = r.item->data(0, kHintRole).toString();
        const QString note = limitNote(r.def);
        QString tip = mixed ? QStringLiteral("<i>") + tr("The selected elements have different values. A change here sets all of them.") + QStringLiteral("</i><br>") + hint : QString();
        if (tip.isEmpty()) tip = isSet(r.def) ? QStringLiteral("<i>") + tr("Set in the file") + QStringLiteral("</i><br>") + hint : hint;
        if (!note.isEmpty()) tip = QStringLiteral("<b>") + note.toHtmlEscaped() + QStringLiteral("</b><br>") + tip;
        r.item->setToolTip(0, tip);
        // A value that the file doesn't set is dimmed, and a limited one has an amber border (see the theme).
        auto mark = [&](const char *name, bool on) {
            if (r.editor->property(name).toBool() == on) return;
            r.editor->setProperty(name, on);
            r.editor->style()->unpolish(r.editor);
            r.editor->style()->polish(r.editor);
            // A color is a box and a swatch in a host, and the theme's rule is for the box.
            for (QLineEdit *inner : r.editor->findChildren<QLineEdit *>()) {
                inner->setProperty(name, on);
                inner->style()->unpolish(inner);
                inner->style()->polish(inner);
            }
        };
        mark("unset", !isSet(r.def));
        mark("warn", !note.isEmpty());
        r.item->setForeground(0, !note.isEmpty() ? Theme::colors().warning : isSet(r.def) ? Theme::colors().text : Theme::colors().textDim);
        if (r.reset) r.reset->setVisible(isSet(r.def));
    }
    for (int k = 0; k < m_tree->topLevelItemCount(); ++k) updateHeader(m_tree->topLevelItem(k));
    if (Node *n = m_session->selected()) {
        m_title->setText(headerText(n));
    }
    m_updating = was;
}
