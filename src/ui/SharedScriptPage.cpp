#include "ui/SharedScriptPage.h"

#include <QFile>
#include <QLabel>
#include <QMessageBox>
#include <QSaveFile>
#include <QTimer>
#include <QVBoxLayout>

#include "core/Project.h"
#include "core/ScriptCheck.h"
#include "ui/ScriptEdit.h"
#include "ui/ScriptFindBar.h"

namespace {

// The names of the files of a project that doesn't name its own.
const QString kGlobal = QStringLiteral("global.muis");
const QString kBoard = QStringLiteral("board.muis");

QString readText(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return QString();
    return QString::fromUtf8(f.readAll()).replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
}

}  // namespace

SharedScriptPage::SharedScriptPage(Project *project, Kind kind, QWidget *parent)
    : QWidget(parent), m_project(project), m_kind(kind), m_edit(new ScriptEdit), m_find(new ScriptFindBar(m_edit)),
      m_summary(new QLabel), m_timer(new QTimer(this))
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    m_summary->setObjectName("scriptTitle");
    m_summary->setContentsMargins(10, 4, 10, 4);
    m_summary->setWordWrap(true);
    layout->addWidget(m_summary);
    layout->addWidget(m_find);
    layout->addWidget(m_edit, 1);

    m_timer->setSingleShot(true);
    m_timer->setInterval(350);
    connect(m_timer, &QTimer::timeout, this, &SharedScriptPage::checkNow);
    m_edit->setUndoRedoEnabled(true);        // the history of a screen doesn't cover these files
    connect(m_edit, &QPlainTextEdit::textChanged, m_timer, qOverload<>(&QTimer::start));
    connect(m_edit, &QPlainTextEdit::textChanged, this, [this] {
        if (isModified() != m_wasModified) {
            m_wasModified = !m_wasModified;
            emit modifiedChanged();
        }
    });
    reload();
}

QString SharedScriptPage::starterText(Kind kind)
{
    if (kind == Kind::Global)
        return QStringLiteral("// Variables and functions that every screen can use. A script of a screen calls them by name.\n");
    return QStringLiteral(
        "// Board declarations: the functions that your firmware provides to scripts, and the events that it raises.\n"
        "// Build Bundle and Export C Code write board_api.h and board_api.c from this file (in the bundle folder\n"
        "// of the output folder). You write the board_<name>() functions in board_api.c, and call\n"
        "// board_raise_<name>() from your main loop. A script that calls one of these with other arguments, or\n"
        "// a function that is not declared here, is a build error.\n"
        "//\n"
        "// A function with arguments and a return value:\n"
        "//   board int adc_read(int channel);\n"
        "//\n"
        "// A struct, and a function that takes a list of them (const means that the function only reads it):\n"
        "//   struct Reading { int minute; float celsius; };\n"
        "//   board void store_log(const Reading rows[]);\n"
        "//\n"
        "// An event that your firmware raises. A screen can define a function with the same name:\n"
        "//   event void temperature_changed(float celsius);\n");
}

QString SharedScriptPage::fileName() const
{
    const QString name = m_kind == Kind::Global ? m_project->globalScript : m_project->boardFile;
    return name.isEmpty() ? (m_kind == Kind::Global ? kGlobal : kBoard) : name;
}

QString SharedScriptPage::title() const
{
    return m_kind == Kind::Global ? tr("Global script") : tr("Board declarations");
}

QString SharedScriptPage::text() const { return m_edit->toPlainText(); }

bool SharedScriptPage::isModified() const { return m_edit->toPlainText() != m_loaded; }

void SharedScriptPage::reload()
{
    const QString name = m_kind == Kind::Global ? m_project->globalScript : m_project->boardFile;
    m_loaded = name.isEmpty() ? QString() : readText(m_project->resolve(name));
    // A file that does not exist starts with comments that say what it is. They are not a change until you edit them.
    if (name.isEmpty() && !QFile::exists(m_project->resolve(fileName()))) m_loaded = starterText(m_kind);
    m_edit->setPlainText(m_loaded);
    m_edit->document()->clearUndoRedoStacks();
    m_wasModified = false;
    emit modifiedChanged();
    checkNow();
}

void SharedScriptPage::checkNow()
{
    m_timer->stop();
    const SharedScriptPage *other = m_peer;
    const QString global = m_kind == Kind::Global ? text() : other ? other->text() : QString();
    const QString board = m_kind == Kind::Board ? text() : other ? other->text() : QString();
    ScriptIntel::Scope scope;
    ScriptCheck::TemplateText templates;
    for (const QString &key : m_project->templates) templates.append({ Project::templateName(key).toUtf8(), m_project->screenXml(key).toUtf8() });
    scope.names = ScriptCheck::typedNames({ { global } }, board, {}, templates, m_project->noFloat);
    const QList<QByteArray> assets = m_project->dataNames();
    for (const QByteArray &a : assets) scope.assets << QString::fromUtf8(a);
    scope.templates = ScriptCheck::templateParts(*m_project);
    m_edit->setScope(scope);
    QList<ScriptCheck::Problem> mine;
    for (const ScriptCheck::Problem &p : ScriptCheck::checkTyped({ { global } }, board, {}, &assets, templates, m_project->noFloat))
        if ((p.block == ScriptCheck::kBoard) == (m_kind == Kind::Board)) mine.append(p);
    m_edit->setProblems(mine);
    m_summary->setText(mine.isEmpty() ? tr("No problems.") : tr("Line %1: %2").arg(mine.first().line).arg(mine.first().message));
}

bool SharedScriptPage::save()
{
    const QString current = m_kind == Kind::Global ? m_project->globalScript : m_project->boardFile;
    const QString body = text();
    if (body == m_loaded) return true;
    const QString target = fileName();
    const QString path = m_project->resolve(target);
    // A file that the project doesn't name yet may be one that you wrote yourself.
    if (current.isEmpty() && QFile::exists(path) && readText(path) != body
        && QMessageBox::question(this, title(), tr("%1 already exists. Replace it?").arg(target),
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return false;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(body.toUtf8()) < 0 || !f.commit()) {
        QMessageBox::warning(this, title(), tr("Couldn't write %1: %2").arg(target, f.errorString()));
        return false;
    }
    m_loaded = body;
    if (current != target) {
        m_project->edit(tr("Add the global script"), [&](Project &p) { (m_kind == Kind::Global ? p.globalScript : p.boardFile) = target; });
    }
    m_wasModified = false;
    emit modifiedChanged();
    return true;
}
