#include "ui/ProjectDialogs.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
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
    QCheckBox *swap, *pack;
    QComboBox *docMemory;
    QComboBox *bundleSplit, *bundleMemory, *sectionMemory[5];
    QTreeWidget *map;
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
    resize(640, 420);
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
    u->docMemory = new QComboBox;
    u->docMemory->setObjectName("documentMemory");
    u->docMemory->addItem(tr("Don't export documents"), QString());
    if (!project->documentMemory.isEmpty()) u->docMemory->addItem(project->documentMemory, project->documentMemory);
    u->docMemory->setCurrentIndex(qMax(0, u->docMemory->findData(project->documentMemory)));
    of->addRow(tr("Store screens as documents in"), u->docMemory);
    u->pack = new QCheckBox(tr("Compress the documents"));
    u->pack->setChecked(project->packDocuments);
    u->pack->setEnabled(!project->documentMemory.isEmpty());
    connect(u->docMemory, &QComboBox::currentIndexChanged, this, [this] { u->pack->setEnabled(!u->docMemory->currentData().toString().isEmpty()); });
    of->addRow(QString(), u->pack);
    auto *dh = new QLabel(tr("For a program that loads its screens at run time. Compressing saves space, but the program needs the decoder, which is about %1 bytes of flash. It pays off above about %2 KB of documents. The build output says how much it saved.").arg(kPackedLoaderBytes).arg(kPackedBreakEvenBytes / 1000.0, 0, 'f', 1));
    dh->setObjectName("dockHint");
    dh->setWordWrap(true);
    of->addRow(QString(), dh);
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
    connect(u->docMemory, &QComboBox::currentIndexChanged, this, [this] { refreshMap(); });
    connect(u->pack, &QCheckBox::toggled, this, [this] { refreshMap(); });
    connect(u->format, &QComboBox::currentIndexChanged, this, [this] { refreshMap(); });
    connect(u->swap, &QCheckBox::toggled, this, [this] { refreshMap(); });
    connect(add, &QPushButton::clicked, this, [this] { syncMemoryLists(); });
    connect(rem, &QPushButton::clicked, this, [this] { syncMemoryLists(); });
    connect(&MemoryMap::instance(), &MemoryMap::sizesChanged, this, [this] { refreshMap(); });
    refreshMap();
    tabs->setCurrentIndex(qBound(0, page, 2));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &ProjectPropertiesDialog::apply);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *l = new QVBoxLayout(this);
    l->addWidget(tabs);
    l->addWidget(buttons);
}

void ProjectPropertiesDialog::syncMemoryLists()
{
    QList<QComboBox *> lists{ u->docMemory, u->bundleMemory };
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
    u->pack->setEnabled(!u->docMemory->currentData().toString().isEmpty());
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
        p.memories = mems;
        p.outputDir = u->output->text().trimmed().isEmpty() ? QStringLiteral("build") : u->output->text().trimmed();
        p.documentMemory = u->docMemory->currentData().toString();
        p.packDocuments = u->pack->isChecked() && !p.documentMemory.isEmpty();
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
    in.documentMemory = u->docMemory->currentData().toString();
    in.packDocuments = u->pack->isChecked() && !in.documentMemory.isEmpty();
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
            const QString kind = e.kind == MapEntry::Document ? tr("screen") : e.kind == MapEntry::Font ? tr("font") : e.kind == MapEntry::Data ? tr("data") : tr("image");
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
