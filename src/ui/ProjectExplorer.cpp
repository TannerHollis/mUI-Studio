#include "ui/ProjectExplorer.h"

#include <QContextMenuEvent>
#include <QFileInfo>
#include <QMenu>

#include "ui/Theme.h"

namespace {
enum Role { RoleType = Qt::UserRole, RoleKey };
enum Type { TProject = 1, TScreens, TResources, TScreen, TResource };
}

ProjectExplorer::ProjectExplorer(Project *project, QWidget *parent) : QTreeWidget(parent), m_project(project)
{
    setHeaderHidden(true);
    setIndentation(14);
    setIconSize(QSize(16, 16));
    setEditTriggers(NoEditTriggers);
    connect(project, &Project::changed, this, &ProjectExplorer::rebuild);
    connect(this, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *it) {
        const int t = it->data(0, RoleType).toInt();
        if (t == TScreen) emit screenActivated(it->data(0, RoleKey).toString());
        else if (t == TResource) emit resourceActivated(it->data(0, RoleKey).toString());
        else if (t == TProject) emit properties();
    });
    rebuild();
}

void ProjectExplorer::setCurrentScreen(const QString &relative)
{
    m_current = relative;
    rebuild();
}

void ProjectExplorer::rebuild()
{
    clear();
    if (!m_project->isOpen()) {
        auto *hint = new QTreeWidgetItem(this, { tr("No project open. Use File ▸ New Project.") });
        hint->setFlags(Qt::ItemIsEnabled);
        hint->setForeground(0, Theme::colors().textDim);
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
}

void ProjectExplorer::contextMenuEvent(QContextMenuEvent *e)
{
    if (!m_project->isOpen()) return;
    QTreeWidgetItem *it = itemAt(e->pos());
    const int t = it ? it->data(0, RoleType).toInt() : 0;
    const QString key = it ? it->data(0, RoleKey).toString() : QString();
    QMenu m;
    if (t == TScreen) {
        m.addAction(tr("Open"), this, [=] { emit screenActivated(key); });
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
