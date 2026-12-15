// The dialogs that describe a project: its hardware, and each resource.
#pragma once

#include <QDialog>

#include "core/MemoryMap.h"
#include "core/Project.h"

// Edits the display, the memories and the output folder.
class ProjectPropertiesDialog : public QDialog {
    Q_OBJECT
public:
    // `page` is 0 for the display, 1 for the memories.
    ProjectPropertiesDialog(Project *project, int page, QWidget *parent = nullptr);

private:
    void apply();
    void refreshMap();
    struct Ui;
    Ui *u;
    Project *m_project;
};

// Edits one resource. Returns the result with resource().
class ResourceDialog : public QDialog {
    Q_OBJECT
public:
    ResourceDialog(Project *project, const Resource &initial, bool isNew, QWidget *parent = nullptr);
    Resource resource() const;

private:
    void sourceChanged();
    void accept() override;
    struct Ui;
    Ui *u;
    Project *m_project;
    Resource m_initial;
    bool m_isNew;
    bool m_nameEdited = false;
};

namespace ProjectUi {
quint32 parseSize(const QString &text, bool *ok = nullptr);   // "8M", "512K", "0x1000"
QString formatSize(quint32 bytes);                             // "8 MB"
}
