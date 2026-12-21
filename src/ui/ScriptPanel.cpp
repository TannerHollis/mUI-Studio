// SPDX-License-Identifier: GPL-3.0-only
#include "core/TargetProfile.h"
#include "ui/ScriptPanel.h"

#include <functional>

#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

#include "core/Commands.h"
#include "core/ScriptCheck.h"
#include "core/ScriptStarter.h"
#include "core/XmlIO.h"
#include "core/Document.h"
#include "core/Session.h"
#include "ui/ScriptEdit.h"
#include "ui/ScriptFindBar.h"
#include <QFile>
#include <functional>
#include "ui/ThemeManager.h"

namespace {

Node *firstScript(Node *n)
{
    if (n->isElement() && n->tag == QLatin1String("script")) return n;
    for (Node *c : n->children)
        if (Node *s = firstScript(c)) return s;
    return nullptr;
}

}  // namespace

ScriptPanel::ScriptPanel(Session *session, QWidget *parent) : QWidget(parent), m_session(session)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_title = new QLabel;
    m_title->setObjectName("scriptTitle");
    m_title->setContentsMargins(10, 4, 10, 4);
    layout->addWidget(m_title);

    m_stack = new QStackedWidget;
    m_edit = new ScriptEdit;
    m_edit->setStarter([this] { return script() ? ScriptStarter::forDocument(m_session->doc()->path(), firstScript(m_session->doc()->root()) == script()) : QString(); });
    m_find = new ScriptFindBar(m_edit);
    layout->addWidget(m_find);
    layout->addWidget(m_stack, 1);

    m_stack->addWidget(m_edit);

    // What shows when the screen has no script.
    auto *empty = new QWidget;
    auto *el = new QVBoxLayout(empty);
    el->addStretch();
    auto *note = new QLabel(tr("This screen has no script."));
    note->setAlignment(Qt::AlignCenter);
    el->addWidget(note);
    auto *add = new QPushButton(tr("Add a script"));
    add->setObjectName("addScript");
    el->addWidget(add, 0, Qt::AlignCenter);
    el->addStretch();
    m_stack->addWidget(empty);
    connect(add, &QPushButton::clicked, this, &ScriptPanel::addScript);

    m_checkTimer = new QTimer(this);
    m_checkTimer->setSingleShot(true);
    m_checkTimer->setInterval(350);
    connect(m_checkTimer, &QTimer::timeout, this, &ScriptPanel::checkNow);
    connect(m_edit, &QPlainTextEdit::textChanged, m_checkTimer, qOverload<>(&QTimer::start));
    connect(m_edit, &QPlainTextEdit::textChanged, this, &ScriptPanel::typed);
    connect(m_session, &Session::selectionChanged, this, [this](Node *n) {
        if (n && n->tag == QLatin1String("script") && n->uid != m_uid) emit showRequested(n);
        retarget();
    });
    connect(m_session, &Session::documentChanged, this, [this] { m_uid = 0; retarget(); });
    connect(m_session, &Session::structureChanged, this, [this] { retarget(); refreshIds(); });
    connect(m_session, &Session::documentChanged, this, &ScriptPanel::refreshIds);
    connect(m_session, &Session::attrChanged, this, [this](Node *, const QString &name) { if (name == "id") refreshIds(); });
    // Undo and Redo change the text of the node. Follow it.
    connect(m_session, &Session::textChanged, this, [this](Node *n) {
        if (n && n->uid == m_uid && shownText(n) != m_edit->toPlainText()) showText(shownText(n));
    });
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this] {
        m_title->setStyleSheet(QStringLiteral("color: %1;").arg(ThemeManager::instance().colors().textDim.name()));
    });
    m_title->setStyleSheet(QStringLiteral("color: %1;").arg(ThemeManager::instance().colors().textDim.name()));
    retarget();
    refreshIds();
}

Node *ScriptPanel::script() const
{
    Document *doc = m_session->doc();
    return (doc && m_uid) ? doc->find(m_uid) : nullptr;
}

// What the editor shows for a script: its text, or the starter sections if it is empty. The sections are not in the
// document until you type, so showing them does not change the project.
QString ScriptPanel::shownText(const Node *n) const
{
    if (!n->text.trimmed().isEmpty()) return n->text;
    const Document *doc = m_session->doc();
    return ScriptStarter::forDocument(doc->path(), firstScript(doc->root()) == n);
}

// Chooses which script to show.
void ScriptPanel::retarget()
{
    Document *doc = m_session->doc();
    Node *shown = nullptr;
    if (doc) {
        Node *sel = m_session->selected();
        if (sel && sel->tag == QLatin1String("script")) shown = sel;
        else if (Node *keep = script()) shown = keep;
        else shown = firstScript(doc->root());
    }
    if (!shown) {
        m_uid = 0;
        m_title->setText(QString());
        m_stack->setCurrentIndex(1);
        return;
    }
    m_stack->setCurrentIndex(0);
    m_kind = shown->attr(QStringLiteral("type"), QStringLiteral("tinyscript"));
    updateTitle();
    if (shown->uid != m_uid || shownText(shown) != m_edit->toPlainText()) {
        m_uid = shown->uid;
        showText(shownText(shown));
    }
}

// Puts text in the editor without sending it back to the document.
void ScriptPanel::showText(const QString &text)
{
    QTextCursor keep = m_edit->textCursor();
    const int position = keep.position();
    m_syncing = true;
    m_edit->setPlainText(text);
    m_syncing = false;
    QTextCursor c = m_edit->textCursor();
    c.setPosition(qMin(position, text.size()));
    m_edit->setTextCursor(c);
}

// The user typed. Send the text to the document as one undoable step.
void ScriptPanel::typed()
{
    if (m_syncing) return;
    Node *n = script();
    if (!n) return;
    const QString text = m_edit->toPlainText();
    if (text == n->text || text == shownText(n)) return;       // the sections of an empty script are not a change
    Document *doc = m_session->doc();
    if (n->attr(QStringLiteral("type")) == QLatin1String("muis")) {
        doc->undo()->push(new SetTextCommand(doc, n, text));
        return;
    }
    // A TinyScript script that you edit is being rewritten.
    doc->undo()->beginMacro(tr("Rewrite script in muis"));
    doc->undo()->push(new SetAttrCommand(doc, n, QStringLiteral("type"), QStringLiteral("muis")));
    doc->undo()->push(new SetTextCommand(doc, n, text));
    doc->undo()->endMacro();
    m_kind = QStringLiteral("muis");
}

void ScriptPanel::addScript()
{
    Document *doc = m_session->doc();
    if (!doc) return;
    auto *n = new Node(QStringLiteral("script"));
    n->attrs.append({ "type", "muis", false });
    n->cdata = true;
    doc->undo()->push(new InsertCommand(doc, doc->root(), int(doc->root()->children.size()), n, tr("Add script")));
    m_session->select(n);
    emit showRequested(n);         // the insert already made it the script on show, so the selection says nothing new
}

// The ids of every element of the screen.
void ScriptPanel::refreshIds()
{
    QSet<QString> ids;
    QHash<QString, QString> tags;
    std::function<void(Node *)> walk = [&](Node *n) {
        if (n->isElement()) {
            const QString id = n->attr(QStringLiteral("id"));
            if (!id.isEmpty()) { ids.insert(id); tags.insert(id, n->tag); }
        }
        for (Node *c : n->children) walk(c);
    };
    if (m_session->doc()) walk(m_session->doc()->root());
    ScriptIntel::Scope scope;
    for (auto it = tags.begin(); it != tags.end(); ++it) scope.elements.insert(it.key(), it.value());
    m_scope = scope;
    m_edit->setScope(scope);
    m_ids = ids.values();
    m_edit->setIds(ids);
    m_checkTimer->start();
}

void ScriptPanel::checkNow()
{
    m_checkTimer->stop();
    if (script() && m_kind == QLatin1String("muis")) {
        checkTypedScript();
        updateTitle();
        return;
    }
    QList<ScriptCheck::Problem> problems;
    if (script()) {
        ScriptCheck::Problem p;
        p.line = 1;
        p.message = tr("This script is TinyScript, which mUI no longer has, so a build refuses it. Rewrite it in muis. Editing it here makes it a muis script.");
        problems << p;
    }
    m_edit->setProblems(problems);
    updateTitle();
}

// The typed scripts of a screen are one program, with the global script and the board declarations. Only the
// problems of the script on show are marked.
void ScriptPanel::checkTypedScript()
{
    const Project *project = m_session->project();
    const auto read = [project](const QString &relative) {
        QFile f(project->resolve(relative));
        if (relative.isEmpty() || !f.open(QIODevice::ReadOnly)) return QString();
        return QString::fromUtf8(f.readAll()).replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    };
    // A template that is open and changed, but not saved, counts as it is on its canvas.
    const_cast<Project *>(project)->collect();
    // Every template is known to the script. The one on show has its own functions too.
    QList<ScriptCheck::TypedBlock> blocks{ { m_sharedText ? m_sharedText(false) : read(project->globalScript) } };
    ScriptCheck::TemplateText templates;
    QByteArray shownTemplate;
    for (const QString &key : project->templates) {
        const bool onShow = key == m_session->doc()->path();
        const QString name = Project::templateName(key);
        if (onShow) shownTemplate = name.toUtf8();
        templates.append({ name.toUtf8(), onShow ? XmlIO::write(m_session->doc()->root(), m_session->doc()->device()).toUtf8()
                                                 : project->screenXml(key).toUtf8() });
    }
    int shown = -1;
    std::function<void(Node *)> walk = [&](Node *n) {
        if (n->tag == QLatin1String("script") && n->attr(QStringLiteral("type")) == QLatin1String("muis")) {
            if (n->uid == m_uid) shown = int(blocks.size());
            blocks.append({ n->uid == m_uid ? m_edit->toPlainText() : n->text, 1, shownTemplate.isEmpty() ? 1 : 0, shownTemplate });
        }
        for (Node *c : n->children) walk(c);
    };
    walk(m_session->doc()->root());
    QList<ScriptCheck::Problem> mine;
    const QString board = m_sharedText ? m_sharedText(true) : read(project->boardFile);
    QHash<int, QByteArray> xml;
    if (shownTemplate.isEmpty()) xml.insert(1, XmlIO::write(m_session->doc()->root(), m_session->doc()->device()).toUtf8());
    ScriptIntel::Scope scope = m_scope;
    scope.templates = ScriptCheck::templateParts(*project);
    scope.names = ScriptCheck::typedNames(blocks, board, xml, templates, project->noFloat, Targets::scriptWithout(project->target, project->noFloat));
    const QList<QByteArray> assets = project->dataNames();
    for (const QByteArray &a : assets) scope.assets << QString::fromUtf8(a);
    m_edit->setScope(scope);
    for (const ScriptCheck::Problem &p : ScriptCheck::checkTyped(blocks, board, xml, &assets, templates, project->noFloat, Targets::scriptWithout(project->target, project->noFloat)))
        if (p.block == shown) mine.append(p);
    m_edit->setProblems(mine);
}

void ScriptPanel::updateTitle()
{
    int errors = 0, warnings = 0, typedWarnings = 0;
    for (const ScriptCheck::Problem &p : m_edit->problems()) (p.exportOnly ? warnings : p.warning ? typedWarnings : errors)++;
    QString t = tr("Script  ·  %1").arg(m_kind);
    if (errors) t += tr("  ·  %n error(s)", nullptr, errors);
    if (typedWarnings) t += tr("  ·  %n warning(s)", nullptr, typedWarnings);
    if (warnings) t += tr("  ·  %n for C export", nullptr, warnings);
    m_title->setText(t);
}
