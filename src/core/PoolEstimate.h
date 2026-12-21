// SPDX-License-Identifier: GPL-3.0-only
// How much memory a project needs, for each feature that the runtime places (docs/MEMORY_DESIGN.md): the screen that is
// loaded, the image rows, the display band, the storage buffer, and the script block. A feature is static, a block of a
// size that you set when you build, or allocated, from your allocator. This follows the runtime's formula for a 32-bit
// board (docs/RUNTIME_SIZE_BREAKDOWN.md), with one page loaded at a time, so the largest page counts and not the sum.
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

class Project;
struct TargetProfile;

struct PoolEstimate {
    struct Page {
        QString key;                // the screen name, or "#Name" for a template
        int bytes = 0;              // what its document, its elements, and their texts and records take
        int elements = 0;
        bool templ = false;         // a template: its copies are added at run time
    };
    QList<Page> pages;              // every screen and template
    QString largestPage;            // the screen, not a template, that needs the most
    int largestBytes = 0;
    int stride = 0;                 // bytes of one line of the display
    bool external = false;          // the project has external memory, so assets are read through a storage buffer
    bool doubleBuffer = true;       // the exported ui_port_display() double buffers, so the band is twice the lines
    int window = 0;                 // the most bytes the loader reads of one element's strings, from the compiled screens
    int vmBytes = 456;              // the script VM, which is separate from the memory blocks
    bool scripts = false;           // a screen has a script
    // What a feature needs, in bytes, or 0 if the project does not use it. `forExport` is for the exported C, where every screen
    // exists at once (so it is the sum of the screens, with a margin) and a block has a header of 8 bytes. `bandLines` is the band
    // that the firmware sets (16 in the exported ui_port_display()).
    int need(const QString &feature, bool forExport, int bandLines = 16) const;
    // Lines for a build report: each feature, static with the size to set, or allocated.
    QStringList describe(const TargetProfile &target, int bandLines = 16, bool onePage = false) const;
    // The bytes of one copy of a template, or 0 if there is none: the figure to add for each copy that can be on a screen.
    int copyBytes = 0;
    QString copyName;
    // What one draw of the largest image takes at once (see mui_image.c): a palette copy for a palette image in external
    // storage, and the decoded row of a compressed image. Each piece rounds up to 8. A scaled image takes one row more, at
    // (width + 2) x factor, and Studio does not know the factor: it is a call of mui_draw_image_scaled() in your code.
    int imageWork = 0;
    QString imageName;
    // The same, for an image of `scale` times its size.
    static int imageNeed(int width, const QString &type, bool rle, bool external, int displayBits, int scale);
};

namespace Pool {

// Rounds a request up as a static block does on a 32-bit board: 4 bytes of header, and `n` rounded up to 4.
int block(int n);

// What `project` needs. A screen with bad XML is skipped. Template copies that scripts add at run time are not counted:
// add the page of a template for each copy that can be on the screen at once.
PoolEstimate estimate(const Project &project);

}  // namespace Pool
