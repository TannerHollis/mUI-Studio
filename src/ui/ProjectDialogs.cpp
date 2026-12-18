#include "ui/ProjectDialogs.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTreeWidget>
#include <QLocale>
#include <QTabWidget>
#include <QVBoxLayout>

#include "core/Exporter.h"
#include "core/Schema.h"
#include "core/TargetProfile.h"
#include "render/Quantizer.h"

namespace ProjectUi {

quint32 parseSize(const QString &text, bool *ok)
{
    static const QRegularExpression re(QStringLiteral("^\\s*(0x[0-9a-fA-F]+|\\d+)\\s*([kKmM]?)[bB]?\\s*$"));
    const auto m = re.match(text);
    if (!m.hasMatch()) { if (ok) *ok = false; return 0; }
    qulonglong v = m.captured(1).toULongLong(nullptr, 0);
    const QString suffix = m.captured(2).toLower();
    if (suffix == "k") v *= 1024;
    else if (suffix == "m") v *= 1024 * 1024;
    if (ok) *ok = v <= 0xFFFFFFFFull;
    return quint32(v);
}

QString formatSize(quint32 b)
{
    if (b && b % (1024 * 1024) == 0) return QStringLiteral("%1 MB").arg(b / (1024 * 1024));
    if (b && b % 1024 == 0) return QStringLiteral("%1 KB").arg(b / 1024);
    return QStringLiteral("%1").arg(b);
}

}  // namespace ProjectUi

// ------------------------------------------------------------------ properties

struct ProjectPropertiesDialog::Ui {
    QLineEdit *name, *output;
    QSpinBox *w, *h;
    QComboBox *format;
    QComboBox *style;
    QCheckBox *swap, *noFloat;
    QComboBox *bundleSplit, *bundleMemory, *sectionMemory[5];
    QTreeWidget *map;
    TargetProfile target;                       // the profile that the Target tab edits
    QComboBox *preset;
    QTreeWidget *targetTree;
    QLabel *targetNote, *presetNote;
    QSpinBox *screensLimit, *elementsLimit;
    QComboBox *memoryProfile;
    QTableWidget *memoryTable;
    QLabel *limitSaves;
    QTableWidget *limitTable;
    QLabel *mapNote;
    QTableWidget *memories;
};

namespace {
// A row keeps a number, so that a list can follow its memory through a new name. Rows of the project also keep the
// name that they had, so that resources can follow too.
constexpr int kRowId = Qt::UserRole + 1, kOldName = Qt::UserRole + 2;

void addMemoryRow(QTableWidget *t, const MemoryRegion &m)
{
    const int r = t->rowCount();
    t->insertRow(r);
    static int lastId = 0;
    auto *name = new QTableWidgetItem(m.name);
    name->setData(kRowId, ++lastId);
    t->setItem(r, 0, name);
    auto *kind = new QComboBox;
    kind->addItems({ QObject::tr("External (storage hook)"), QObject::tr("Memory-mapped") });
    kind->setCurrentIndex(m.kind == MemoryRegion::Kind::Mapped ? 1 : 0);
    t->setCellWidget(r, 1, kind);
    t->setItem(r, 2, new QTableWidgetItem(QStringLiteral("0x%1").arg(m.base, 8, 16, QLatin1Char('0')).toUpper().replace("0X", "0x")));
    t->setItem(r, 3, new QTableWidgetItem(ProjectUi::formatSize(m.size)));
    t->setItem(r, 4, new QTableWidgetItem(ProjectUi::formatSize(m.align)));
    t->setRowHeight(r, 28);
}
}

ProjectPropertiesDialog::ProjectPropertiesDialog(Project *project, int page, QWidget *parent)
    : QDialog(parent), u(new Ui), m_project(project)
{
    setWindowTitle(tr("Project Properties"));
    resize(700, 860);
    auto *tabs = new QTabWidget;

    // Display
    auto *display = new QWidget;
    auto *df = new QFormLayout(display);
    u->name = new QLineEdit(project->name());
    u->w = new QSpinBox;
    u->h = new QSpinBox;
    for (QSpinBox *s : { u->w, u->h }) { s->setRange(8, 4096); s->setButtonSymbols(QAbstractSpinBox::NoButtons); }
    u->w->setValue(project->display.width);
    u->h->setValue(project->display.height);
    u->format = new QComboBox;
    for (const QString &f : Quantizer::formats()) u->format->addItem(Quantizer::displayName(f), f);
    u->format->setCurrentIndex(qMax(0, u->format->findData(project->display.format)));
    u->swap = new QCheckBox(tr("Swap the bytes of each pixel (many SPI controllers need this)"));
    u->swap->setChecked(project->display.swapBytes);
    auto syncSwap = [this] { u->swap->setEnabled(u->format->currentData().toString() == "rgb565"); };
    connect(u->format, &QComboBox::currentIndexChanged, this, syncSwap);
    syncSwap();
    df->addRow(tr("Project name"), u->name);
    df->addRow(tr("Width"), u->w);
    df->addRow(tr("Height"), u->h);
    df->addRow(tr("Color depth"), u->format);
    df->addRow(QString(), u->swap);
    // The target of the scripts: a firmware that is built without float has no code for it.
    u->noFloat = new QCheckBox(tr("Scripts can use float (the firmware has floating-point code)"));
    u->noFloat->setObjectName("scriptFloat");
    u->noFloat->setChecked(!project->noFloat);
    u->noFloat->setToolTip(tr("Turn it off for firmware built with MUI_SC_FLOAT=0, which saves flash. A script that uses float then fails to build."));
    df->addRow(QString(), u->noFloat);
    u->style = new QComboBox;
    u->style->setObjectName("screenStyle");
    const QStringList labels{ tr("Dark"), tr("Light"), tr("Black and white"), tr("mUI Light"), tr("mUI Dark") };   // as in DisplayConfig::styles()
    for (int i = 0; i < labels.size(); ++i) u->style->addItem(labels[i], DisplayConfig::styles().at(i));
    u->style->setCurrentIndex(qMax(0, u->style->findData(project->display.style)));
    df->addRow(tr("Screen style"), u->style);
    tabs->addTab(display, tr("Display"));

    // Memories
    auto *mem = new QWidget;
    auto *ml = new QVBoxLayout(mem);
    auto *hint = new QLabel(tr("Each memory gets one .bin file. Program it at the base address. Resources go in the memory you choose for them."));
    hint->setWordWrap(true);
    hint->setObjectName("dockHint");
    ml->addWidget(hint);
    u->memories = new QTableWidget(0, 5);
    u->memories->setObjectName("memoryTable");
    u->memories->setHorizontalHeaderLabels({ tr("Name"), tr("Kind"), tr("Base address"), tr("Size"), tr("Alignment") });
    u->memories->horizontalHeader()->setStretchLastSection(true);
    u->memories->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    u->memories->verticalHeader()->hide();
    u->memories->setSelectionBehavior(QAbstractItemView::SelectRows);
    for (const MemoryRegion &m : project->memories) {
        addMemoryRow(u->memories, m);
        u->memories->item(u->memories->rowCount() - 1, 0)->setData(kOldName, m.name);
    }
    ml->addWidget(u->memories, 1);
    auto *row = new QHBoxLayout;
    auto *add = new QPushButton(tr("Add Memory"));
    auto *rem = new QPushButton(tr("Remove"));
    row->addWidget(add);
    row->addWidget(rem);
    row->addStretch(1);
    ml->addLayout(row);
    connect(add, &QPushButton::clicked, this, [this] {
        addMemoryRow(u->memories, MemoryRegion{ QStringLiteral("mem%1").arg(u->memories->rowCount() + 1), MemoryRegion::Kind::External, 0, 1024 * 1024, 4096 });
    });
    connect(rem, &QPushButton::clicked, this, [this] {
        const int r = u->memories->currentRow();
        if (r >= 0) u->memories->removeRow(r);
    });
    tabs->addTab(mem, tr("Memories"));

    // Output
    auto *out = new QWidget;
    auto *of = new QFormLayout(out);
    u->output = new QLineEdit(project->outputDir);
    of->addRow(tr("Output folder"), u->output);
    auto *oh = new QLabel(tr("Relative to the project file. Studio writes the .bin files and assets.h here."));
    oh->setObjectName("dockHint");
    of->addRow(QString(), oh);
    // The bundle of Build Bundle.
    u->bundleSplit = new QComboBox;
    u->bundleSplit->setObjectName("bundleSplit");
    u->bundleSplit->addItems({ tr("One file, ui.bin"), tr("One file for each section") });
    u->bundleSplit->setCurrentIndex(project->bundle.split ? 1 : 0);
    of->addRow(tr("Bundle"), u->bundleSplit);
    auto memoryCombo = [&](const QString &name, const QString &none, const QString &current) {
        auto *c = new QComboBox;
        c->setObjectName(name);
        c->addItem(none, QString());
        if (!current.isEmpty()) c->addItem(current, current);
        c->setCurrentIndex(qMax(0, c->findData(current)));
        return c;
    };
    u->bundleMemory = memoryCombo("bundleMemory", tr("Not set"), project->bundle.memory);
    u->bundleMemory->setToolTip(tr("Where ui.bin goes. With one file for each section, where the table of the sections goes, and each section that is set to The bundle memory."));
    of->addRow(tr("Bundle memory"), u->bundleMemory);
    const QString sectionLabels[5] = { tr("Screens"), tr("Scripts"), tr("Fonts"), tr("Images"), tr("Data") };
    for (int i = 0; i < 5; ++i) {
        u->sectionMemory[i] = memoryCombo(QStringLiteral("sectionMemory%1").arg(i), tr("The bundle memory"), project->bundle.sectionMemory[i]);
        of->addRow(sectionLabels[i], u->sectionMemory[i]);
        u->sectionMemory[i]->setEnabled(project->bundle.split);
        connect(u->bundleSplit, &QComboBox::currentIndexChanged, u->sectionMemory[i], [c = u->sectionMemory[i]](int index) { c->setEnabled(index == 1); });
    }
    // Where everything lands, with the sizes the baker gives. It follows the fields of this dialog.
    auto *mh = new QLabel(tr("Memory map"));
    of->addRow(mh);
    u->map = new QTreeWidget;
    u->map->setObjectName("memoryMap");
    u->map->setHeaderLabels({ tr("Name"), tr("Address"), tr("Size") });
    u->map->setRootIsDecorated(true);
    u->map->setMinimumHeight(150);
    u->map->header()->setStretchLastSection(false);
    u->map->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    of->addRow(u->map);
    u->mapNote = new QLabel;
    u->mapNote->setObjectName("dockHint");
    u->mapNote->setWordWrap(true);
    of->addRow(u->mapNote);
    tabs->addTab(out, tr("Output"));
    syncMemoryLists();
    connect(u->memories, &QTableWidget::itemChanged, this, [this] { syncMemoryLists(); });
    connect(u->format, &QComboBox::currentIndexChanged, this, [this] { refreshMap(); });
    connect(u->swap, &QCheckBox::toggled, this, [this] { refreshMap(); });
    connect(add, &QPushButton::clicked, this, [this] { syncMemoryLists(); });
    connect(rem, &QPushButton::clicked, this, [this] { syncMemoryLists(); });
    connect(&MemoryMap::instance(), &MemoryMap::sizesChanged, this, [this] { refreshMap(); });
    refreshMap();
    // Target: what the board supports. The designer is kept inside it.
    auto *target = new QWidget;
    auto *tl = new QVBoxLayout(target);
    u->target = project->target;
    auto *intro = new QLabel(tr("What does your board support? Turn off what it can't do or what you don't want, and Studio keeps the screens and scripts inside that. Nothing is deleted: a screen that goes outside it is listed when you build."));
    intro->setWordWrap(true);
    intro->setObjectName("dockHint");
    tl->addWidget(intro);
    auto *presetRow = new QHBoxLayout;
    presetRow->addWidget(new QLabel(tr("Start from")));
    u->preset = new QComboBox;
    u->preset->setObjectName("targetPreset");
    for (const Targets::Preset &p : Targets::presets()) u->preset->addItem(p.title, p.name);
    u->preset->addItem(tr("Custom"), QString());
    presetRow->addWidget(u->preset, 1);
    auto *match = new QPushButton(tr("Match my firmware…"));
    match->setObjectName("matchFirmware");
    match->setToolTip(tr("Read your firmware's config header, compiler options, or a report of its MUI_* settings. Studio only reads the file."));
    presetRow->addWidget(match);
    tl->addLayout(presetRow);
    u->presetNote = new QLabel;
    u->presetNote->setObjectName("presetNote");
    u->presetNote->setWordWrap(true);
    tl->addWidget(u->presetNote);
    u->targetTree = new QTreeWidget;
    u->targetTree->setObjectName("targetTree");
    u->targetTree->setHeaderLabels({ tr("Supported"), tr("Saves (estimate)") });
    u->targetTree->header()->setStretchLastSection(false);
    u->targetTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    u->targetTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    u->targetTree->setMinimumHeight(300);
    tl->addWidget(u->targetTree, 1);
    auto *limits = new QFormLayout;
    u->screensLimit = new QSpinBox;
    u->screensLimit->setObjectName("limitScreens");
    u->elementsLimit = new QSpinBox;
    u->elementsLimit->setObjectName("limitElements");
    for (QSpinBox *s : { u->screensLimit, u->elementsLimit }) { s->setRange(0, 9999); s->setSpecialValueText(tr("No limit")); }
    u->screensLimit->setValue(project->target.limits.value("screens"));
    u->elementsLimit->setValue(project->target.limits.value("elements"));
    u->memoryProfile = new QComboBox;
    u->memoryProfile->setObjectName("targetMemoryProfile");
    for (const Targets::MemProfile &m : Targets::memProfiles()) {
        u->memoryProfile->addItem(m.title, m.key);
        u->memoryProfile->setItemData(u->memoryProfile->count() - 1, m.about, Qt::ToolTipRole);
    }
    u->memoryProfile->setCurrentIndex(qMax(0, u->memoryProfile->findData(project->target.memProfile)));
    u->memoryProfile->setToolTip(tr("Where the memory of each feature comes from. A static feature is a block of a size that you set when you build, so nothing is allocated. An allocated feature uses your allocator (malloc on a PC). Change a row in the table to differ from the profile."));
    limits->addRow(tr("Memory profile:"), u->memoryProfile);
    // The five features: static with a size, or allocated.
    u->memoryTable = new QTableWidget(0, 3);
    u->memoryTable->setObjectName("memoryFeatures");
    u->memoryTable->setHorizontalHeaderLabels({ tr("Feature"), tr("Memory"), tr("Size") });
    u->memoryTable->verticalHeader()->hide();
    u->memoryTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    u->memoryTable->setSelectionMode(QAbstractItemView::NoSelection);
    u->memoryTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    u->memoryTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    u->memoryTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    for (const Targets::MemFeature &f : Targets::memFeatures()) {
        const int r = u->memoryTable->rowCount();
        u->memoryTable->insertRow(r);
        auto *name = new QTableWidgetItem(f.title);
        name->setToolTip(f.holds + QStringLiteral("\n") + f.macro);
        u->memoryTable->setItem(r, 0, name);
        auto *mode = new QComboBox;
        mode->setObjectName(QStringLiteral("memMode:") + f.key);
        mode->addItem(tr("Static"), "static");
        mode->addItem(tr("Allocator"), "alloc");
        mode->setProperty("feature", f.key);
        u->memoryTable->setCellWidget(r, 1, mode);
        auto *size = new QSpinBox;
        size->setObjectName(QStringLiteral("memSize:") + f.key);
        size->setRange(0, 16000000);
        size->setSuffix(tr(" bytes"));
        size->setSpecialValueText(tr("What the report computes"));
        size->setValue(project->target.memSize.value(f.key));
        size->setProperty("feature", f.key);
        u->memoryTable->setCellWidget(r, 2, size);
        connect(mode, &QComboBox::currentIndexChanged, this, [this] { refreshTarget(); });
        connect(size, &QSpinBox::valueChanged, this, [this] { refreshTarget(); });
    }
    u->memoryTable->setMaximumHeight(190);
    limits->addRow(u->memoryTable);
    // The rows show the profile; a row that you change is kept as yours.
    const auto syncRows = [this](const TargetProfile &t) {
        for (const Targets::MemFeature &f : Targets::memFeatures())
            if (auto *mode = u->memoryTable->findChild<QComboBox *>(QStringLiteral("memMode:") + f.key)) {
                const QSignalBlocker quiet(mode);
                mode->setCurrentIndex(mode->findData(Targets::memAlloc(t, f.key) ? "alloc" : "static"));
            }
    };
    syncRows(project->target);
    connect(u->memoryProfile, &QComboBox::activated, this, [this, syncRows] {
        TargetProfile t;
        t.memProfile = u->memoryProfile->currentData().toString();
        syncRows(t);          // choosing a profile sets the five rows to it
        refreshTarget();
    });
    limits->addRow(tr("Most screens"), u->screensLimit);    limits->addRow(tr("Most screens"), u->screensLimit);
    limits->addRow(tr("Most elements on a screen"), u->elementsLimit);
    tl->addLayout(limits);
    // The limits of the runtime. Set the ones that your firmware has, and Studio checks the ones that it can see in a screen.
    u->limitTable = new QTableWidget(0, 5);
    u->limitTable->setObjectName("limitTable");
    u->limitTable->setHorizontalHeaderLabels({ tr("Limit of the runtime"), tr("Your board"), tr("Default"), tr("RAM each"), tr("Checked") });
    u->limitTable->verticalHeader()->hide();
    u->limitTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    u->limitTable->setSelectionMode(QAbstractItemView::NoSelection);
    u->limitTable->setMinimumHeight(150);
    u->limitTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    u->limitTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    u->limitTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    u->limitTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    u->limitTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    for (const Targets::LimitRow &row : Targets::limitRows()) {
        const int r = u->limitTable->rowCount();
        u->limitTable->insertRow(r);
        auto *name = new QTableWidgetItem(row.name);
        name->setToolTip(tr("%1\nPast it: %2").arg(row.key, row.over));
        u->limitTable->setItem(r, 0, name);
        auto *spin = new QSpinBox;
        spin->setObjectName(QStringLiteral("limit:") + row.key);
        spin->setRange(0, 16000000);
        spin->setSpecialValueText(tr("Default"));
        spin->setValue(project->target.limits.value(row.key));
        spin->setProperty("limitKey", row.key);
        u->limitTable->setCellWidget(r, 1, spin);
        u->limitTable->setItem(r, 2, new QTableWidgetItem(row.defaultValue ? QString::number(row.defaultValue) : tr("the firmware")));
        const QString where = row.enforced ? tr("In each screen, by Studio") : row.check == 1 ? tr("In a screen, by the compiler") : row.check == 2 ? tr("In a script") :
                              row.check == 3 ? tr("By the firmware at load") : tr("On the board");
        const QString each = row.each <= 0 ? QString() : tr("%1 B, %2").arg(row.each).arg(row.cost == 1 ? tr("static") : row.cost == 2 ? tr("stack") : tr("memory"));
        u->limitTable->setItem(r, 3, new QTableWidgetItem(each));
        u->limitTable->setItem(r, 4, new QTableWidgetItem(where));
        connect(spin, &QSpinBox::valueChanged, this, [this] { refreshTarget(); });
    }
    tl->addWidget(u->limitTable);
    u->limitSaves = new QLabel;
    u->limitSaves->setObjectName("limitSaves");
    tl->addWidget(u->limitSaves);
    u->targetNote = new QLabel;
    u->targetNote->setObjectName("targetNote");
    u->targetNote->setWordWrap(true);
    tl->addWidget(u->targetNote);
    tabs->addTab(target, tr("Target"));
    {
        QString current = u->target.preset.isEmpty() ? QString() : u->target.preset;
        if (u->target.isFull()) current = QStringLiteral("full");
        u->preset->setCurrentIndex(qMax(0, u->preset->findData(current)));
        if (u->preset->currentData().toString().isEmpty()) u->preset->setCurrentIndex(u->preset->count() - 1);
    }
    connect(u->preset, &QComboBox::activated, this, [this] {
        const QString name = u->preset->currentData().toString();
        if (name.isEmpty()) return;
        u->target = Targets::preset(name);
        u->noFloat->setChecked(!u->target.offSwitches.contains("MUI_SC_FLOAT"));     // float has its own setting
        u->target.offSwitches.remove("MUI_SC_FLOAT");
        refreshTarget();
    });
    connect(u->targetTree, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *it, int) {
        const QString key = it->data(0, Qt::UserRole).toString();
        if (key.isEmpty() || it->flags() == Qt::NoItemFlags) return;
        const bool on = it->checkState(0) == Qt::Checked;
        if (key == QLatin1String("MUI_SC_FLOAT")) { u->noFloat->setChecked(on); }
        u->target = it->data(0, Qt::UserRole + 1).toBool() ? Targets::withTag(u->target, key, on) : Targets::withSwitch(u->target, key, on);
        if (key == QLatin1String("MUI_SC_FLOAT")) u->target.offSwitches.remove(key);       // float has its own setting
        u->preset->setCurrentIndex(u->preset->count() - 1);
        refreshTarget();
    });
    connect(match, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, tr("Match my firmware"), QString(), tr("Config or report (*.h *.txt *.cfg *.cmake *.mk);;All files (*)"));
        if (!path.isEmpty()) importFirmware(path);
    });
    connect(u->noFloat, &QCheckBox::toggled, this, [this] { refreshTarget(); });
    connect(u->screensLimit, &QSpinBox::valueChanged, this, [this] { refreshTarget(); });
    connect(u->elementsLimit, &QSpinBox::valueChanged, this, [this] { refreshTarget(); });
    refreshTarget();
    tabs->setCurrentIndex(qBound(0, page, 3));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &ProjectPropertiesDialog::apply);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *l = new QVBoxLayout(this);
    l->addWidget(tabs);
    l->addWidget(buttons);
}

bool ProjectPropertiesDialog::importFirmware(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        u->targetNote->setText(tr("Couldn't read %1: %2").arg(path, f.errorString()));
        return false;
    }
    const Targets::Imported in = Targets::fromFirmware(QString::fromUtf8(f.readAll()));
    if (in.found == 0) {
        u->targetNote->setText(tr("%1 sets none of the runtime's switches, so nothing changed. Look for lines such as #define MUI_USE_LABEL 1.").arg(QFileInfo(path).fileName()));
        return false;
    }
    u->target = in.profile;
    u->target.preset.clear();
    u->noFloat->setChecked(!in.noFloat);
    u->preset->setCurrentIndex(u->preset->count() - 1);
    refreshTarget();
    u->targetNote->setText(tr("Matched %1: %n setting(s) read.", nullptr, in.found).arg(QFileInfo(path).fileName()) +
                           (in.unknown.isEmpty() ? QString() : QStringLiteral("\n") + tr("Not known to this version: %1.").arg(in.unknown.mid(0, 6).join(QStringLiteral(", ")))) +
                           QStringLiteral("\n") + u->targetNote->text());
    return true;
}

void ProjectPropertiesDialog::refreshTarget()
{
    static bool busy = false;
    if (busy) return;
    busy = true;
    TargetProfile p = u->target;
    // What a preset measured covers a whole firmware. A profile of your own has only the sum of its items, an estimate.
    QString measured;
    for (const Targets::Preset &pr : Targets::presets())
        if (pr.name == p.preset && !p.preset.isEmpty())
            measured = tr("%1: %2. Measured on a Cortex-M0+ at -Os with the test firmware, without the pool: %3 bytes of flash and %4 bytes of RAM%5.")
                           .arg(pr.title, pr.about).arg(pr.flash).arg(pr.ram).arg(pr.engine ? QString() : tr(", and no script engine"));
    u->presetNote->setText(measured.isEmpty() ? tr("A profile of your own. Its sizes are estimates: the sum of what each item saves.") : measured);
    p.memProfile = u->memoryProfile->currentData().toString();
    p.memMode.clear();
    p.memSize.clear();
    for (const Targets::MemFeature &f : Targets::memFeatures()) {
        auto *mode = u->memoryTable->findChild<QComboBox *>(QStringLiteral("memMode:") + f.key);
        auto *size = u->memoryTable->findChild<QSpinBox *>(QStringLiteral("memSize:") + f.key);
        TargetProfile base;
        base.memProfile = p.memProfile;
        if (mode && (mode->currentData().toString() == "alloc") != Targets::memAlloc(base, f.key)) p.memMode.insert(f.key, mode->currentData().toString());
        if (size && size->value() > 0) p.memSize.insert(f.key, size->value());
        if (size && mode) size->setEnabled(mode->currentData().toString() == "static");
    }
    p.limits.remove("screens");
    p.limits.remove("elements");
    for (int r = 0; r < u->limitTable->rowCount(); ++r)
        if (auto *spin = qobject_cast<QSpinBox *>(u->limitTable->cellWidget(r, 1))) {
            const QString key = spin->property("limitKey").toString();
            if (spin->value() > 0) p.limits.insert(key, spin->value());
            else p.limits.remove(key);
        }
    if (u->screensLimit->value() > 0) p.limits.insert("screens", u->screensLimit->value());
    if (u->elementsLimit->value() > 0) p.limits.insert("elements", u->elementsLimit->value());
    u->target = p;
    u->limitSaves->setText(Targets::limitRamSaved(p) > 0 ? tr("The limits that you lowered give back about %1 bytes of RAM.").arg(Targets::limitRamSaved(p)) : tr("Lower a limit to give back its RAM. Each unit costs the bytes in the RAM each column."));
    const bool noFloat = !u->noFloat->isChecked();
    const QSet<QString> off = Targets::effectiveOff(p, noFloat);
    {
        const QSignalBlocker quiet(u->targetTree);
        // The rows are made once, and later only their checks change: this runs while an item reports its own change.
        const bool fresh = u->targetTree->topLevelItemCount() == 0;
        QHash<QString, QTreeWidgetItem *> groups;
        QHash<QString, QTreeWidgetItem *> existing;
        for (int g = 0; g < u->targetTree->topLevelItemCount(); ++g)
            for (int k = 0; k < u->targetTree->topLevelItem(g)->childCount(); ++k)
                existing.insert(u->targetTree->topLevelItem(g)->child(k)->data(0, Qt::UserRole).toString(), u->targetTree->topLevelItem(g)->child(k));
        for (const Targets::Item &it : Targets::items()) {
            if (!fresh) {
                const bool isOff = it.isTag ? off.contains(QStringLiteral("<%1>").arg(it.key)) : off.contains(it.key);
                if (QTreeWidgetItem *row = existing.value(it.key)) row->setCheckState(0, isOff ? Qt::Unchecked : Qt::Checked);
                continue;
            }
            QTreeWidgetItem *&group = groups[it.group];
            if (!group) {
                group = new QTreeWidgetItem(u->targetTree, { it.group });
                QFont f = group->font(0);
                f.setBold(true);
                group->setFont(0, f);
                group->setFlags(Qt::ItemIsEnabled);
                group->setExpanded(true);
            }
            const QString key = it.key;
            const bool isOff = it.isTag ? off.contains(QStringLiteral("<%1>").arg(key)) : off.contains(key);
            const TagDef *def = it.isTag ? Schema::find(key) : nullptr;
            const QString title = it.isTag ? (def ? def->title : key) : (it.about.isEmpty() ? key : it.about);
            auto *row = new QTreeWidgetItem(group, { title, it.flash ? tr("%1 bytes").arg(it.flash) : QString() });
            row->setData(0, Qt::UserRole, key);
            row->setData(0, Qt::UserRole + 1, it.isTag);
            row->setCheckState(0, isOff ? Qt::Unchecked : Qt::Checked);
            row->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
            row->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
            row->setToolTip(0, it.isTag ? (def ? def->help : key) : key);
        }
    }
    const int saved = Targets::savedFlash(p, noFloat);
    const QList<Targets::Violation> v = Targets::violations(*m_project, p, noFloat);
    QString text = tr("Leaving these out saves about %1 bytes of flash. That is an estimate, because items that share code save a bit less.").arg(saved);
    if (!v.isEmpty()) {
        QStringList lines;
        for (const Targets::Violation &x : v.mid(0, 4)) lines << x.text;
        text += QStringLiteral("\n") + tr("The project uses what is off, so it will not build until you change it:") + QStringLiteral("\n") + lines.join(QLatin1Char('\n'));
        if (v.size() > 4) text += tr("\n…and %n more", nullptr, int(v.size()) - 4);
    }
    u->targetNote->setText(text);
    busy = false;
}

void ProjectPropertiesDialog::syncMemoryLists()
{
    QList<QComboBox *> lists{ u->bundleMemory };
    for (QComboBox *c : u->sectionMemory) lists << c;
    for (QComboBox *c : std::as_const(lists)) {
        const int id = c->currentData(kRowId).toInt();
        const QString saved = c->currentData().toString();          // until the list is first filled
        int choice = 0;
        {
            const QSignalBlocker quiet(c);
            while (c->count() > 1) c->removeItem(1);
            for (int r = 0; r < u->memories->rowCount(); ++r) {
                const QTableWidgetItem *item = u->memories->item(r, 0);
                if (!item) continue;
                const QString name = item->text().trimmed();
                c->addItem(name, name);
                c->setItemData(c->count() - 1, item->data(kRowId), kRowId);
                if (id ? item->data(kRowId).toInt() == id : name == saved) choice = c->count() - 1;
            }
            c->setCurrentIndex(choice);
        }
    }
    refreshMap();
}

void ProjectPropertiesDialog::apply()
{
    QList<MemoryRegion> mems;
    for (int r = 0; r < u->memories->rowCount(); ++r) {
        MemoryRegion m;
        m.name = u->memories->item(r, 0)->text().trimmed();
        m.kind = static_cast<QComboBox *>(u->memories->cellWidget(r, 1))->currentIndex() == 1 ? MemoryRegion::Kind::Mapped
                                                                                              : MemoryRegion::Kind::External;
        bool okBase, okSize, okAlign;
        m.base = ProjectUi::parseSize(u->memories->item(r, 2)->text(), &okBase);
        m.size = ProjectUi::parseSize(u->memories->item(r, 3)->text(), &okSize);
        m.align = ProjectUi::parseSize(u->memories->item(r, 4)->text(), &okAlign);
        if (!okBase || !okSize || !okAlign) {
            QMessageBox::warning(this, windowTitle(), tr("Row %1 has a number that can't be read. Use values such as 0x90000000, 8M or 4096.").arg(r + 1));
            return;
        }
        mems.append(m);
    }
    Project candidate;
    candidate.memories = mems;
    candidate.display.width = u->w->value();
    candidate.display.height = u->h->value();
    QStringList problems;
    for (const QString &p : candidate.validate())
        if (!p.contains(tr("resource"), Qt::CaseInsensitive) && !p.contains(tr("file for"))) problems << p;
    if (!problems.isEmpty()) {
        QMessageBox::warning(this, windowTitle(), problems.join('\n'));
        return;
    }
    QHash<QString, QString> renamed;
    for (int r = 0; r < u->memories->rowCount(); ++r) {
        const QString old = u->memories->item(r, 0)->data(kOldName).toString();
        if (!old.isEmpty() && old != mems[r].name) renamed.insert(old, mems[r].name);
    }
    m_project->edit(tr("Change project properties"), [&](Project &p) {
        for (Resource &res : p.resources) res.memory = renamed.value(res.memory, res.memory);
        p.setName(u->name->text().trimmed());
        p.display.width = u->w->value();
        p.display.height = u->h->value();
        p.display.format = u->format->currentData().toString();
        p.display.swapBytes = u->swap->isChecked() && p.display.format == "rgb565";
        p.display.style = u->style->currentData().toString();
        p.noFloat = !u->noFloat->isChecked();
        p.target = u->target;
        p.memories = mems;
        p.outputDir = u->output->text().trimmed().isEmpty() ? QStringLiteral("build") : u->output->text().trimmed();
        p.bundle.split = u->bundleSplit->currentIndex() == 1;
        p.bundle.memory = u->bundleMemory->currentData().toString();
        for (int i = 0; i < 5; ++i) p.bundle.sectionMemory[i] = u->sectionMemory[i]->currentData().toString();
    });
    accept();
}

// -------------------------------------------------------------------- resource

struct ResourceDialog::Ui {
    QLineEdit *source, *name, *ranges;
    QComboBox *memory, *imageType, *bpp;
    QCheckBox *rle, *kerning;
    QSpinBox *size;
    QWidget *imageBox, *fontBox;
    QLabel *kindLabel;
};

ResourceDialog::ResourceDialog(Project *project, const Resource &initial, bool isNew, QWidget *parent)
    : QDialog(parent), u(new Ui), m_project(project), m_initial(initial), m_isNew(isNew)
{
    setWindowTitle(isNew ? tr("Add Resource") : tr("Resource Properties"));
    resize(520, 0);
    auto *form = new QFormLayout;

    u->source = new QLineEdit(initial.source);
    auto *browse = new QPushButton(tr("Browse…"));
    browse->setMinimumWidth(80);
    auto *srcRow = new QHBoxLayout;
    srcRow->addWidget(u->source, 1);
    srcRow->addWidget(browse);
    form->addRow(tr("File"), srcRow);
    u->kindLabel = new QLabel;
    u->kindLabel->setObjectName("dockHint");
    form->addRow(QString(), u->kindLabel);

    u->name = new QLineEdit(initial.name);
    form->addRow(tr("Name"), u->name);
    u->memory = new QComboBox;
    for (const MemoryRegion &m : project->memories) u->memory->addItem(m.name);
    u->memory->setCurrentText(initial.memory.isEmpty() && !project->memories.isEmpty() ? project->memories[0].name : initial.memory);
    form->addRow(tr("Memory"), u->memory);

    u->imageBox = new QWidget;
    auto *il = new QFormLayout(u->imageBox);
    il->setContentsMargins(0, 0, 0, 0);
    u->imageType = new QComboBox;
    struct T { const char *id, *text; };
    static const T types[] = { { "native", "Full color (the display's format)" }, { "native-alpha", "Full color with transparency" },
                               { "argb", "32-bit color with transparency" }, { "a8", "Mask, 8-bit (tinted when drawn)" },
                               { "a4", "Mask, 4-bit" }, { "a2", "Mask, 2-bit" }, { "a1", "Mask, 1-bit" },
                               { "p8", "Palette, 256 colors" }, { "p4", "Palette, 16 colors" }, { "p2", "Palette, 4 colors" },
                               { "p1", "Palette, 2 colors" } };
    for (const T &t : types) u->imageType->addItem(tr(t.text), QString(t.id));
    u->imageType->setCurrentIndex(qMax(0, u->imageType->findData(initial.imageType)));
    u->rle = new QCheckBox(tr("Compress with run-length encoding"));
    u->rle->setChecked(initial.rle);
    il->addRow(tr("Type"), u->imageType);
    il->addRow(QString(), u->rle);
    form->addRow(u->imageBox);

    u->fontBox = new QWidget;
    auto *fl = new QFormLayout(u->fontBox);
    fl->setContentsMargins(0, 0, 0, 0);
    u->size = new QSpinBox;
    u->size->setRange(4, 200);
    u->size->setSuffix(tr(" px"));
    u->size->setValue(initial.fontSize);
    u->bpp = new QComboBox;
    for (int b : { 1, 2, 4, 8 }) u->bpp->addItem(tr("%1-bit smoothing").arg(b), b);
    u->bpp->setCurrentIndex(qMax(0, u->bpp->findData(initial.bpp)));
    u->ranges = new QLineEdit(initial.ranges);
    u->ranges->setPlaceholderText(tr("ascii, latin1, 0x20AC, 0x2190-0x21FF"));
    u->kerning = new QCheckBox(tr("Include kerning"));
    u->kerning->setChecked(initial.kerning);
    fl->addRow(tr("Size"), u->size);
    fl->addRow(tr("Smoothing"), u->bpp);
    fl->addRow(tr("Characters"), u->ranges);
    fl->addRow(QString(), u->kerning);
    form->addRow(u->fontBox);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &ResourceDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *l = new QVBoxLayout(this);
    l->addLayout(form);
    l->addWidget(buttons);

    connect(u->name, &QLineEdit::textEdited, this, [this] { m_nameEdited = true; });
    connect(u->source, &QLineEdit::textChanged, this, &ResourceDialog::sourceChanged);
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString p = QFileDialog::getOpenFileName(this, tr("Choose a file"), m_project->dir(),
                                                       tr("All files (*);;Fonts and images (*.ttf *.otf *.png)"));
        if (!p.isEmpty()) u->source->setText(m_project->relativeTo(p));
    });
    m_nameEdited = !isNew;
    sourceChanged();
}

void ResourceDialog::sourceChanged()
{
    const Resource::Kind kind = Project::kindOf(u->source->text());
    const bool font = kind == Resource::Kind::Font, data = kind == Resource::Kind::Data;
    u->fontBox->setVisible(font);
    u->imageBox->setVisible(!font && !data);
    u->kindLabel->setText(u->source->text().isEmpty() ? QString() : font ? tr("This is a font.")
                          : data ? tr("This is data, which scripts read with asset(\"%1\").").arg(u->name->text()) : tr("This is an image."));
    if (!m_nameEdited) {
        QString n = QFileInfo(u->source->text()).completeBaseName();
        n.replace(QRegularExpression("[^A-Za-z0-9_]"), "_");
        if (!n.isEmpty() && n[0].isDigit()) n.prepend('_');
        u->name->setText(n);
    }
}

Resource ResourceDialog::resource() const
{
    Resource r = m_initial;
    r.source = u->source->text().trimmed();
    r.name = u->name->text().trimmed();
    r.memory = u->memory->currentText();
    r.kind = Project::kindOf(r.source);
    r.imageType = u->imageType->currentData().toString();
    r.rle = u->rle->isChecked();
    r.fontSize = u->size->value();
    r.bpp = u->bpp->currentData().toInt();
    r.ranges = u->ranges->text().trimmed().isEmpty() ? QStringLiteral("ascii") : u->ranges->text().trimmed();
    r.kerning = u->kerning->isChecked();
    return r;
}

void ResourceDialog::accept()
{
    const Resource r = resource();
    QString problem;
    if (r.source.isEmpty() || !QFileInfo::exists(m_project->resolve(r.source))) problem = tr("Choose a file that exists.");
    else if (!Project::isIdentifier(r.name)) problem = tr("The name must start with a letter or underscore and use only letters, digits and underscores. Exported code uses it as a C name.");
    else if (r.memory.isEmpty()) problem = tr("Add a memory to the project first.");
    else
        for (const Resource &o : m_project->resources)
            if (o.name.compare(r.name, Qt::CaseInsensitive) == 0 && (m_isNew || o.name != m_initial.name))
                problem = tr("Another resource already has this name.");
    if (!problem.isEmpty()) { QMessageBox::warning(this, windowTitle(), problem); return; }
    QDialog::accept();
}

// -------------------------------------------------------------------- memory map

namespace {
QString bytes(quint32 n) { return QLocale().toString(n) + QStringLiteral(" B"); }
}

void ProjectPropertiesDialog::refreshMap()
{
    MapInput in = MapInput::of(*m_project);
    in.memories.clear();
    for (int r = 0; r < u->memories->rowCount(); ++r) {
        if (!u->memories->item(r, 0) || !u->memories->item(r, 2) || !u->memories->item(r, 3) || !u->memories->item(r, 4)) return;
        MemoryRegion m;
        m.name = u->memories->item(r, 0)->text().trimmed();
        bool a, b, c;
        m.base = ProjectUi::parseSize(u->memories->item(r, 2)->text(), &a);
        m.size = ProjectUi::parseSize(u->memories->item(r, 3)->text(), &b);
        m.align = ProjectUi::parseSize(u->memories->item(r, 4)->text(), &c);
        if (!a || !b || !c) continue;                       // a number is still being typed
        in.memories << m;
    }
    const QString fmt = u->format->currentData().toString();
    in.bakerFormat = fmt == QLatin1String("rgb565") && u->swap->isChecked() ? QStringLiteral("rgb565swap") : fmt;

    const QList<MapMemory> map = MemoryMap::instance().plan(in);
    u->map->clear();
    bool pending = false, overflow = false;
    for (const MapMemory &m : map) {
        auto *top = new QTreeWidgetItem(u->map);
        QString head = tr("%1: %2 of %3 used, %4 free").arg(m.name, bytes(m.used), bytes(m.capacity), bytes(m.free()));
        if (m.pending) head += tr(" (so far)");
        top->setText(0, head);
        top->setText(1, QStringLiteral("0x%1").arg(m.base, 8, 16, QLatin1Char('0')).toUpper().replace("0X", "0x"));
        top->setText(2, bytes(m.capacity));
        QFont f = top->font(0);
        f.setBold(true);
        top->setFont(0, f);
        if (m.overflow()) {
            overflow = true;
            for (int c = 0; c < 3; ++c) top->setForeground(c, QColor(0xD0, 0x50, 0x50));
            top->setText(0, head + tr(" — %1 too many").arg(bytes(m.used - m.capacity)));
        }
        for (const MapEntry &e : m.entries) {
            auto *row = new QTreeWidgetItem(top);
            const QString kind = e.kind == MapEntry::Font ? tr("font") : e.kind == MapEntry::Data ? tr("data") : tr("image");
            row->setText(0, QStringLiteral("%1  (%2)").arg(e.name, kind));
            row->setText(1, QStringLiteral("0x%1").arg(e.address, 8, 16, QLatin1Char('0')).toUpper().replace("0X", "0x"));
            if (!e.error.isEmpty()) {
                row->setText(2, tr("can't tell"));
                row->setToolTip(2, e.error);
                row->setToolTip(0, e.error);
                row->setForeground(2, QColor(0xD0, 0x50, 0x50));
            } else if (e.pending) {
                row->setText(2, tr("baking…"));
                pending = true;
            } else {
                row->setText(2, bytes(e.size));
            }
        }
        top->setExpanded(true);
    }
    u->mapNote->setText(pending ? tr("Sizes come from the baker, and they arrive as it finishes.")
                                : overflow ? tr("A memory is too small for what it holds.")
                                           : tr("Each size is what the build writes. No need to build to see it."));
}
