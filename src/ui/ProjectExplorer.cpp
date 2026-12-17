#include "ui/ProjectExplorer.h"

#include <QContextMenuEvent>
#include <QFile>
#include <QFileInfo>
#include <QKeyEvent>
#include <QMenu>
#include <QTimer>

#include "core/XmlIO.h"

#include "ui/Theme.h"

namespace {
enum Role { RoleType = Qt::UserRole, RoleKey, RoleOrdinal };
enum Type { TProject = 1, TScreens, TResources, TScreen, TResource, TRootScript, TScript };

// The script elements of a tree, in document order.
void findScripts(const Node *node, QList<const Node *> &out)
{
    if (!node) return;
    if (node->isElement() && node->tag == QLatin1String("script")) out << node;
    for (const Node *c : node->children) findScripts(c, out);
}
}

ProjectExplorer::ProjectExplorer(Project *project, QWidget *parent) : QTreeWidget(parent), m_project(project)
{
    setHeaderHidden(true);
    setIndentation(14);
    setIconSize(QSize(16, 16));
    setEditTriggers(EditKeyPressed);
    connect(project, &Project::changed, this, &ProjectExplorer::rebuild);
    connect(this, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *it) {
        const int t = it->data(0, RoleType).toInt();
        if (t == TScreen) emit screenActivated(it->data(0, RoleKey).toString());
        else if (t == TResource) emit resourceActivated(it->data(0, RoleKey).toString());
        else if (t == TProject) emit properties();
        else if (t == TRootScript) emit rootScriptActivated();
    });
    // Showing a script can rebuild the tree, so it waits until the click is over.
    connect(this, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *it) {
        if (it->data(0, RoleType).toInt() != TScript) return;
        const QString screen = it->data(0, RoleKey).toString();
        const int ordinal = it->data(0, RoleOrdinal).toInt();
        QTimer::singleShot(0, this, [this, screen, ordinal] { emit scriptActivated(screen, ordinal); });
    });
    connect(this, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *it) {
        if (m_building || it->data(0, RoleType).toInt() != TScript) return;
        const QString screen = it->data(0, RoleKey).toString(), name = it->text(0).trimmed();
        const int ordinal = it->data(0, RoleOrdinal).toInt();
        queueRebuild();                             // shows the old name again if nothing changes
        if (!name.isEmpty()) QTimer::singleShot(0, this, [this, screen, ordinal, name] { emit renameScript(screen, ordinal, name); });
    });
    rebuild();
}

void ProjectExplorer::setCurrentScreen(const QString &relative)
{
    m_current = relative;
    rebuild();
}

void ProjectExplorer::queueRebuild()
{
    if (m_queued) return;
    m_queued = true;
    QTimer::singleShot(0, this, [this] { if (m_queued) rebuild(); });
}

void ProjectExplorer::selectScript(const QString &screen, int ordinal)
{
    m_scriptScreen = screen;
    m_scriptOrdinal = ordinal;
    if (QTreeWidgetItem *s = screenItem(screen))
        if (QTreeWidgetItem *it = s->child(ordinal)) setCurrentItem(it);
}

QTreeWidgetItem *ProjectExplorer::screenItem(const QString &relative) const
{
    for (QTreeWidgetItemIterator it(const_cast<ProjectExplorer *>(this)); *it; ++it)
        if ((*it)->data(0, RoleType).toInt() == TScreen && (*it)->data(0, RoleKey).toString() == relative) return *it;
    return nullptr;
}

void ProjectExplorer::rebuild()
{
    m_queued = false;
    m_building = true;
    clear();
    if (!m_project->isOpen()) {
        auto *hint = new QTreeWidgetItem(this, { tr("No project open. Use File ▸ New Project.") });
        hint->setFlags(Qt::ItemIsEnabled);
        hint->setForeground(0, Theme::colors().textDim);
        m_building = false;
        return;
    }
    auto folder = [](QTreeWidgetItem *parent, const QString &text, int type) {
        auto *it = new QTreeWidgetItem(parent, { text });
        QFont f = it->font(0);
        f.setBold(true);
        it->setFont(0, f);
        it->setData(0, RoleType, type);
        return it;
    };
    auto *root = new QTreeWidgetItem(this, { m_project->name().isEmpty() ? tr("Project") : m_project->name() });
    root->setIcon(0, Icons::get("device"));
    root->setData(0, RoleType, TProject);
    root->setToolTip(0, m_project->path());

    auto *global = new QTreeWidgetItem(root, { tr("Root script (global)") });
    global->setData(0, RoleType, TRootScript);
    global->setToolTip(0, tr("global.muis: variables and functions for every screen. Double-click to edit."));
    auto *screens = folder(root, tr("Screens"), TScreens);
    for (const QString &s : m_project->screens) {
        auto *it = new QTreeWidgetItem(screens, { QFileInfo(s).completeBaseName() });
        it->setIcon(0, Icons::get("panel"));
        it->setData(0, RoleType, TScreen);
        it->setData(0, RoleKey, s);
        it->setToolTip(0, s);
        if (s == m_current) {
            QFont f = it->font(0);
            f.setBold(true);
            it->setFont(0, f);
        }

        const Document *open = m_document ? m_document(s) : nullptr;
        std::unique_ptr<Node> read;
        const Node *tree = open ? open->root() : nullptr;
        if (!tree) {
            QFile file(m_project->resolve(s));
            if (file.open(QIODevice::ReadOnly)) {
                XmlResult r = XmlIO::parse(QString::fromUtf8(file.readAll()));
                if (r.ok()) read = std::move(r.root);
                tree = read.get();
            }
        }
        QList<const Node *> scripts;
        findScripts(tree, scripts);
        for (int i = 0; i < scripts.size(); ++i) {
            QString label = scripts[i]->attr(QStringLiteral("name"));
            if (label.isEmpty()) label = tr("script %1").arg(i + 1);
            auto *script = new QTreeWidgetItem(it, { label });
            script->setData(0, RoleType, TScript);
            script->setData(0, RoleKey, s);
            script->setData(0, RoleOrdinal, i);
            script->setFlags(script->flags() | Qt::ItemIsEditable);
            if (scripts[i]->attr(QStringLiteral("type")) != QLatin1String("muis"))
                script->setToolTip(0, tr("A TinyScript script"));
        }
    }
    auto *res = folder(root, tr("Resources"), TResources);
    for (const Resource &r : m_project->resources) {
        auto *it = new QTreeWidgetItem(res, { QStringLiteral("%1   ·   %2").arg(r.name, r.memory) });
        it->setIcon(0, Icons::get(r.kind == Resource::Kind::Font ? "label" : "image"));
        it->setData(0, RoleType, TResource);
        it->setData(0, RoleKey, r.name);
        it->setToolTip(0, r.source);
    }
    expandAll();
    selectScript(m_scriptScreen, m_scriptOrdinal);
    m_building = false;
}

// Keeps Delete for a script row, and not for the element that is selected on the canvas.
bool ProjectExplorer::event(QEvent *e)
{
    if (e->type() == QEvent::ShortcutOverride && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Delete && currentItem()
        && currentItem()->data(0, RoleType).toInt() == TScript) {
        e->accept();
        return true;
    }
    return QTreeWidget::event(e);
}

void ProjectExplorer::keyPressEvent(QKeyEvent *e)
{
    QTreeWidgetItem *it = currentItem();
    if (e->key() == Qt::Key_Delete && it && it->data(0, RoleType).toInt() == TScript) {
        emit removeScript(it->data(0, RoleKey).toString(), it->data(0, RoleOrdinal).toInt());
        return;
    }
    QTreeWidget::keyPressEvent(e);
}

void ProjectExplorer::contextMenuEvent(QContextMenuEvent *e)
{
    if (!m_project->isOpen()) return;
    QTreeWidgetItem *it = itemAt(e->pos());
    const int t = it ? it->data(0, RoleType).toInt() : 0;
    const QString key = it ? it->data(0, RoleKey).toString() : QString();
    const int ordinal = it ? it->data(0, RoleOrdinal).toInt() : 0;
    QMenu m;
    if (t == TRootScript) {
        m.addAction(tr("Edit"), this, [this] { emit rootScriptActivated(); });
        m.addSeparator();
    } else if (t == TScript) {
        m.addAction(tr("Add Script"), this, [=] { emit addScript(key); });
        m.addAction(tr("Rename"), this, [this] { if (currentItem()) editItem(currentItem()); });
        m.addAction(tr("Remove"), this, [=] { emit removeScript(key, ordinal); });
        m.addAction(tr("Move Up"), this, [=] { emit moveScript(key, ordinal, -1); });
        m.addAction(tr("Move Down"), this, [=] { emit moveScript(key, ordinal, 1); });
        m.addSeparator();
        setCurrentItem(it);
    } else if (t == TScreen) {
        m.addAction(tr("Open"), this, [=] { emit screenActivated(key); });
        m.addAction(tr("Add Script"), this, [=] { emit addScript(key); });
        m.addAction(tr("Remove from Project"), this, [=] { emit removeScreen(key); });
        m.addSeparator();
    } else if (t == TResource) {
        m.addAction(tr("Edit…"), this, [=] { emit resourceActivated(key); });
        m.addAction(tr("Remove from Project"), this, [=] { emit removeResource(key); });
        m.addSeparator();
    }
    m.addAction(tr("Add New Screen…"), this, [this] { emit addScreen(); });
    m.addAction(tr("Add Resource…"), this, [this] { emit addResource(); });
    m.addSeparator();
    m.addAction(tr("Project Properties…"), this, [this] { emit properties(); });
    m.exec(e->globalPos());
}
