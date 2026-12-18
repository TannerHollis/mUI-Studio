// How much of the runtime's memory pool a project needs. The loader allocates nothing else: the display band, the storage
// buffer, and the page that is loaded all come from one pool that the firmware gives to mui_rt_set_pool(). This follows the
// runtime's formula (docs/RUNTIME_SIZE_BREAKDOWN.md, "The pool") for a 32-bit board, with one page loaded at a time, so
// the largest page counts and not the sum.
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

class Project;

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
    int bandPerLine = 0;            // what each line of the band costs, with its block header, as a rule of thumb
    int window = 0;                 // the most bytes the loader reads of one element's strings, from the compiled screens
    int vmBytes = 456;              // the script VM, which is separate from the pool
    bool scripts = false;           // a screen has a script
    // Lines for a build report, with the pool for a band of `bandLines` lines (and twice that for double buffering).
    QStringList describe(int bandLines = 8, const QString &memory = QStringLiteral("pool"), int workBuffer = 0, bool workOff = false) const;
    // The pool for a display band of `lines` lines, one buffer or two, and a storage buffer of `storage` bytes (0 for none).
    int total(int lines, bool doubleBuffer, int storage, int workBuffer = 0, bool workOff = false) const;
    // What a program of exported C needs: it creates every screen at once, so it is the sum of the screens, with a margin.
    // `bandLines` is the band that ui_port_display() sets (16), and `storage` the buffer of mui_storage_init() (0 if the project has no
    // external memory).
    int exported(int bandLines = 16, int storage = 0) const;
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

// Rounds a request up as the pool does on a 32-bit board: 4 bytes of header, and `n` rounded up to 4.
int block(int n);

// What `project` needs. A screen with bad XML is skipped. Template copies that scripts add at run time are not counted:
// add the page of a template for each copy that can be on the screen at once.
PoolEstimate estimate(const Project &project);

}  // namespace Pool
