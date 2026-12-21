// SPDX-License-Identifier: GPL-3.0-only
// The dialogs that describe a project: its hardware, and each resource.
#pragma once

#include <QDialog>

#include "core/MemoryMap.h"
#include "core/Project.h"

// Edits the display, the memories, and the output, and writes them into the project when the user accepts. Use it
// from the GUI thread only.
class ProjectPropertiesDialog : public QDialog {
    Q_OBJECT
public:
    // `page` is 0 for the display, 1 for the memories, 2 for the output, and 3 for the target: what the board supports.
    ProjectPropertiesDialog(Project *project, int page, QWidget *parent = nullptr);

    // Reads the MUI_* settings of a firmware's config header or report into the Target tab. Returns false, with a note, when
    // it can't read the file or it sets none of the runtime's switches.
    bool importFirmware(const QString &path);

private:
    void apply();
    void refreshMap();
    // Shows the working profile of the Target tab in its checklist and its totals.
    void refreshTarget();
    // Fills the memory lists of the Output tab from the rows of the Memories tab, and keeps each choice.
    void syncMemoryLists();
    struct Ui;
    Ui *u;
    Project *m_project;
};

// Edits one font or image. Call `resource()` after `exec()` returns `Accepted`. Use it from the GUI thread only.
class ResourceDialog : public QDialog {
    Q_OBJECT
public:
    // `initial` fills the fields. `isNew` is true when the user is adding a resource, which lets the name follow the file.
    ResourceDialog(Project *project, const Resource &initial, bool isNew, QWidget *parent = nullptr);
    // The resource that the fields describe.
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
// Reads a size such as "8M", "512K", or "0x1000". Sets `ok` to false, and returns 0, if the text isn't a size.
quint32 parseSize(const QString &text, bool *ok = nullptr);
// Writes a size such as "8 MB".
QString formatSize(quint32 bytes);
}
