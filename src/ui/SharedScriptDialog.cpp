#include "ui/SharedScriptDialog.h"

#include <QDialogButtonBox>
#include <QFile>
#include <QLabel>
#include <QMessageBox>
#include <QSaveFile>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

#include "core/Project.h"
#include "core/ScriptCheck.h"
#include "ui/ScriptEdit.h"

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

SharedScriptDialog::SharedScriptDialog(Project *project, QWidget *parent)
    : QDialog(parent), m_project(project), m_global(new ScriptEdit), m_board(new ScriptEdit),
      m_tabs(new QTabWidget), m_summary(new QLabel), m_timer(new QTimer(this))
{
    setWindowTitle(tr("Global Script"));
    resize(640, 480);
    if (!project->globalScript.isEmpty()) m_loadedGlobal = readText(project->resolve(project->globalScript));
    if (!project->boardFile.isEmpty()) m_loadedBoard = readText(project->resolve(project->boardFile));

    auto *layout = new QVBoxLayout(this);
    m_tabs->addTab(m_global, tr("Global script"));
    m_tabs->addTab(m_board, tr("Board declarations"));
    layout->addWidget(m_tabs, 1);
    m_summary->setWordWrap(true);
    layout->addWidget(m_summary);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &SharedScriptDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &SharedScriptDialog::reject);

    m_timer->setSingleShot(true);
    m_timer->setInterval(350);
    connect(m_timer, &QTimer::timeout, this, &SharedScriptDialog::checkNow);
    for (ScriptEdit *e : { m_global, m_board }) {
        e->setTyped(true);
        e->setUndoRedoEnabled(true);        // the screen's undo history doesn't cover these files
        e->setPlainText(e == m_global ? m_loadedGlobal : m_loadedBoard);
        e->document()->clearUndoRedoStacks();
        connect(e, &QPlainTextEdit::textChanged, m_timer, qOverload<>(&QTimer::start));
    }
    checkNow();
}

void SharedScriptDialog::checkNow()
{
    m_timer->stop();
    QList<ScriptCheck::Problem> global, board;
    ScriptIntel::Scope scope;
    ScriptCheck::TemplateText templates;
    for (const QString &key : m_project->templates) templates.append({ Project::templateName(key).toUtf8(), m_project->screenXml(key).toUtf8() });
    scope.names = ScriptCheck::typedNames({ { m_global->toPlainText() } }, m_board->toPlainText(), {}, templates);
    const QList<QByteArray> assets = m_project->dataNames();
    for (const QByteArray &a : assets) scope.assets << QString::fromUtf8(a);
    scope.templates = ScriptCheck::templateParts(*m_project);
    m_global->setScope(scope);
    for (const ScriptCheck::Problem &p : ScriptCheck::checkTyped({ { m_global->toPlainText() } }, m_board->toPlainText(), {}, &assets, templates))
        (p.block == ScriptCheck::kBoard ? board : global).append(p);
    m_global->setProblems(global);
    m_board->setProblems(board);

    QStringList lines;
    if (!global.isEmpty()) lines << tr("Global script, line %1: %2").arg(global.first().line).arg(global.first().message);
    if (!board.isEmpty()) lines << tr("Board declarations, line %1: %2").arg(board.first().line).arg(board.first().message);
    m_summary->setText(lines.isEmpty() ? tr("No problems.") : lines.join(QLatin1Char('\n')));
}

bool SharedScriptDialog::changed() const
{
    return m_global->toPlainText() != m_loadedGlobal || m_board->toPlainText() != m_loadedBoard;
}

bool SharedScriptDialog::save()
{
    QString globalName = m_project->globalScript, boardName = m_project->boardFile;
    const auto write = [this](const ScriptEdit *edit, QString &loaded, QString &name, const QString &fallback) {
        const QString text = edit->toPlainText();
        if (text == loaded) return true;
        const QString target = name.isEmpty() ? fallback : name;
        const QString path = m_project->resolve(target);
        // A file that the project doesn't name yet may be one that you wrote yourself.
        if (name.isEmpty() && QFile::exists(path) && readText(path) != text
            && QMessageBox::question(this, windowTitle(), tr("%1 already exists. Replace it?").arg(target),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
            return false;
        QSaveFile f(path);
        if (!f.open(QIODevice::WriteOnly) || f.write(text.toUtf8()) < 0 || !f.commit()) {
            QMessageBox::warning(this, windowTitle(), tr("Couldn't write %1: %2").arg(target, f.errorString()));
            return false;
        }
        loaded = text;
        name = target;
        return true;
    };
    const bool ok = write(m_global, m_loadedGlobal, globalName, kGlobal) && write(m_board, m_loadedBoard, boardName, kBoard);
    if (globalName != m_project->globalScript || boardName != m_project->boardFile) {
        m_project->edit(tr("Add the global script"), [&](Project &p) {
            p.globalScript = globalName;
            p.boardFile = boardName;
        });
    }
    return ok;
}

void SharedScriptDialog::accept()
{
    if (save()) QDialog::accept();
}

void SharedScriptDialog::reject()
{
    if (changed()
        && QMessageBox::question(this, windowTitle(), tr("Discard your changes?"), QMessageBox::Discard | QMessageBox::Cancel,
                                 QMessageBox::Cancel) != QMessageBox::Discard)
        return;
    QDialog::reject();
}
