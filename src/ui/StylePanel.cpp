// SPDX-License-Identifier: GPL-3.0-only
#include "ui/StylePanel.h"

#include "core/Project.h"
#include "core/TargetProfile.h"

#include <QFontDatabase>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

#include "core/Commands.h"
#include "core/Document.h"
#include "core/Schema.h"
#include "core/Session.h"
#include "core/StyleRules.h"
#include "ui/ThemeManager.h"

namespace {

Node *firstStyle(Node *n)
{
    if (n->isElement() && n->tag == QLatin1String("style")) return n;
    for (Node *c : n->children)
        if (Node *s = firstStyle(c)) return s;
    return nullptr;
}

}  // namespace

StylePanel::StylePanel(Session *session, QWidget *parent) : QWidget(parent), m_session(session)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    m_title = new QLabel;
    m_title->setObjectName("styleTitle");
    m_title->setContentsMargins(10, 4, 10, 4);
    layout->addWidget(m_title);

    m_stack = new QStackedWidget;
    layout->addWidget(m_stack, 1);
    m_edit = new QPlainTextEdit;
    m_edit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_edit->setTabStopDistance(m_edit->fontMetrics().horizontalAdvance(QLatin1Char(' ')) * 2);
    m_edit->setPlaceholderText(tr("button { radius: 4 }\n.danger { bg: #C43E3E; color: white }"));
    m_stack->addWidget(m_edit);

    auto *empty = new QWidget;
    auto *el = new QVBoxLayout(empty);
    el->addStretch();
    auto *note = new QLabel(tr("This screen has no style rules. A rule sets the look of every element with a tag or a class."));
    note->setWordWrap(true);
    note->setAlignment(Qt::AlignCenter);
    el->addWidget(note);
    auto *add = new QPushButton(tr("Add style rules"));
    add->setObjectName("addStyle");
    el->addWidget(add, 0, Qt::AlignCenter);
    el->addStretch();
    m_stack->addWidget(empty);
    connect(add, &QPushButton::clicked, this, &StylePanel::addStyle);

    m_problems = new QLabel;
    m_problems->setObjectName("styleProblems");
    m_problems->setWordWrap(true);
    m_problems->setContentsMargins(10, 2, 10, 4);
    layout->addWidget(m_problems);

    m_checkTimer = new QTimer(this);
    m_checkTimer->setSingleShot(true);
    m_checkTimer->setInterval(300);
    connect(m_checkTimer, &QTimer::timeout, this, &StylePanel::checkNow);
    connect(m_edit, &QPlainTextEdit::textChanged, m_checkTimer, qOverload<>(&QTimer::start));
    connect(m_edit, &QPlainTextEdit::textChanged, this, &StylePanel::typed);
    connect(m_session, &Session::selectionChanged, this, [this](Node *n) {
        if (n && n->tag == QLatin1String("style") && n->uid != m_uid) emit showRequested();
        retarget();
    });
    connect(m_session, &Session::documentChanged, this, [this] { m_uid = 0; retarget(); });
    connect(m_session, &Session::structureChanged, this, [this] { retarget(); });
    // Undo and Redo change the text of the node. Follow it.
    connect(m_session, &Session::textChanged, this, [this](Node *n) {
        if (n && n->uid == m_uid && n->text != m_edit->toPlainText()) showText(n->text);
    });
    auto dim = [this] {
        const QString c = ThemeManager::instance().colors().textDim.name();
        m_title->setStyleSheet(QStringLiteral("color: %1;").arg(c));
        m_problems->setStyleSheet(QStringLiteral("color: %1;").arg(ThemeManager::instance().colors().textDim.name()));
    };
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, dim);
    dim();
    retarget();
}

Node *StylePanel::style() const
{
    Document *doc = m_session->doc();
    return (doc && m_uid) ? doc->find(m_uid) : nullptr;
}

void StylePanel::retarget()
{
    Document *doc = m_session->doc();
    Node *shown = nullptr;
    if (doc) {
        Node *sel = m_session->selected();
        if (sel && sel->tag == QLatin1String("style")) shown = sel;
        else if (Node *keep = style()) shown = keep;
        else shown = firstStyle(doc->root());
    }
    if (!shown) {
        m_uid = 0;
        m_stack->setCurrentIndex(1);
        m_title->setText(tr("Style rules"));
        m_problems->clear();
        return;
    }
    m_stack->setCurrentIndex(0);
    if (shown->uid != m_uid || shown->text != m_edit->toPlainText()) {
        m_uid = shown->uid;
        showText(shown->text);
    }
    checkNow();
}

void StylePanel::showText(const QString &text)
{
    const int position = m_edit->textCursor().position();
    m_syncing = true;
    m_edit->setPlainText(text);
    m_syncing = false;
    QTextCursor c = m_edit->textCursor();
    c.setPosition(qMin(position, text.size()));
    m_edit->setTextCursor(c);
}

void StylePanel::typed()
{
    if (m_syncing) return;
    Node *n = style();
    if (!n) return;
    const QString text = m_edit->toPlainText();
    if (text == n->text) return;
    m_session->doc()->undo()->push(new SetTextCommand(m_session->doc(), n, text));
}

void StylePanel::addStyle()
{
    Document *doc = m_session->doc();
    if (!doc) return;
    auto *n = new Node(QStringLiteral("style"));
    n->cdata = true;
    n->text = QString();
    // The rules go first, because an element only gets the rules that come before it.
    doc->undo()->push(new InsertCommand(doc, doc->root(), 0, n, tr("Add style rules")));
    m_session->select(n);
}

void StylePanel::checkNow()
{
    m_checkTimer->stop();
    QStringList tags;
    for (const TagDef &t : Schema::tags()) tags << t.tag;
    // What the board's target leaves out is a problem in a rule too.
    QMap<QString, QString> off;
    if (const Project *p = m_session->project())
        for (const QString &key : { "bg", "color", "radius", "border", "border-color", "shadow", "opacity" })
            if (!Targets::attributeAllowed(p->target, key, p->noFloat))
                off.insert(key, QObject::tr("The target of this project leaves out %1.").arg(Targets::switchOfAttribute(key)));
    const auto problems = style() ? StyleRules::check(m_edit->toPlainText(), tags, off) : QList<StyleRules::Problem>();
    QStringList lines;
    for (const auto &p : problems) lines << tr("Line %1: %2").arg(p.line).arg(p.text);
    m_problems->setText(lines.mid(0, 4).join(QLatin1Char('\n')) + (lines.size() > 4 ? tr("\n…and %n more", nullptr, int(lines.size()) - 4) : QString()));
    m_title->setText(problems.isEmpty() ? tr("Style rules") : tr("Style rules  ·  %n problem(s)", nullptr, int(problems.size())));
}

QString StylePanel::problemText() const { return m_problems->text(); }
