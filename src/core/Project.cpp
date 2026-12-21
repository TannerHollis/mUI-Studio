// SPDX-License-Identifier: GPL-3.0-only
#include <QDirIterator>
#include "core/Project.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>

#include "core/XmlIO.h"

namespace {

const char *const kBundleSections[5] = { "screens", "scripts", "fonts", "images", "data" };

QString esc(const QString &s)
{
    QString o = s;
    o.replace('&', "&amp;").replace('<', "&lt;").replace('"', "&quot;");
    return o;
}

QString hex(quint32 v) { return QStringLiteral("0x%1").arg(v, 8, 16, QLatin1Char('0')).toUpper().replace("0X", "0x"); }

quint32 parseNumber(const QString &s, quint32 fallback)
{
    bool ok = false;
    const qulonglong v = s.trimmed().toULongLong(&ok, 0);
    return ok && v <= 0xFFFFFFFFull ? quint32(v) : fallback;
}

}  // namespace

bool Project::isIdentifier(const QString &s)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
    return re.match(s).hasMatch();
}

QString Project::dir() const { return m_path.isEmpty() ? QString() : QFileInfo(m_path).absolutePath(); }

QString Project::resolve(const QString &relative) const
{
    return QDir::cleanPath(QFileInfo(relative).isAbsolute() ? relative : QDir(dir()).filePath(relative));
}

QString Project::relativeTo(const QString &absolute) const
{
    return QDir(dir()).relativeFilePath(absolute);
}

MemoryRegion *Project::memory(const QString &n)
{
    for (MemoryRegion &m : memories)
        if (m.name == n) return &m;
    return nullptr;
}

const MemoryRegion *Project::memory(const QString &n) const
{
    for (const MemoryRegion &m : memories)
        if (m.name == n) return &m;
    return nullptr;
}

Resource *Project::resource(const QString &n)
{
    for (Resource &r : resources)
        if (r.name == n) return &r;
    return nullptr;
}

namespace {

// One project edit: the project before, and the project after.
class ProjectEditCommand : public QUndoCommand {
public:
    ProjectEditCommand(Project *p, const QString &text, Project::State before, Project::State after)
        : m_p(p), m_before(std::move(before)), m_after(std::move(after))
    {
        setText(text);
    }
    // The text of a screen is not a setting: a screen that stays keeps what it has. A screen that goes away is kept
    // as it is at that moment, so that it comes back the same.
    void undo() override
    {
        m_p->collect();
        m_after.screenText = m_p->screenText;
        m_p->restore(m_before);
    }
    void redo() override
    {
        if (m_first) { m_first = false; return; }      // the change is already made
        m_p->collect();
        m_before.screenText = m_p->screenText;
        m_p->restore(m_after);
    }

private:
    Project *m_p;
    Project::State m_before, m_after;
    bool m_first = true;
};

}  // namespace

Project::Project(QObject *parent) : QObject(parent)
{
    // Undoing back to the saved state leaves the project unmodified.
    connect(&m_undo, &QUndoStack::cleanChanged, this, [this](bool clean) {
        m_modified = !clean;
        emit changed();
    });
}

Project::State Project::state() const { return { m_name, display, memories, resources, screens, templates, screenText, outputDir, guides, globalScript, boardFile, bundle, noFloat, target }; }

void Project::restore(const State &s)
{
    m_name = s.name;
    display = s.display;
    memories = s.memories;
    resources = s.resources;
    QHash<QString, QString> text;
    for (const QString &name : s.screens + s.templates)
        text.insert(name, has(name) && screenText.contains(name) ? screenText.value(name) : s.screenText.value(name, blankScreen()));
    screens = s.screens;
    templates = s.templates;
    screenText = text;
    outputDir = s.outputDir;
    bundle = s.bundle;
    guides = s.guides;
    globalScript = s.globalScript;
    noFloat = s.noFloat;
    target = s.target;
    boardFile = s.boardFile;
    emit changed();
}

void Project::edit(const QString &text, const std::function<void(Project &)> &change)
{
    collect();
    const State before = state();
    change(*this);
    m_undo.push(new ProjectEditCommand(this, text, before, state()));
    emit changed();
}

void Project::create(const QString &path, const QString &name)
{
    m_path = path;
    m_name = name;
    display = DisplayConfig();
    memories = { MemoryRegion{ QStringLiteral("qspi"), MemoryRegion::Kind::External, 0x90000000u, 8u * 1024 * 1024, 4096 } };
    resources.clear();
    screens.clear();
    templates.clear();
    screenText.clear();
    m_savedText.clear();
    guides.clear();
    globalScript.clear();
    noFloat = false;
    target = TargetProfile();
    boardFile.clear();
    outputDir = QStringLiteral("build");
    bundle = BundleSettings();
    m_undo.clear();
    m_modified = true;
    m_undo.resetClean();
    emit opened();
    emit changed();
}

void Project::close()
{
    m_path.clear();
    m_name.clear();
    bundle = BundleSettings();
    memories.clear();
    resources.clear();
    screens.clear();
    templates.clear();
    screenText.clear();
    m_savedText.clear();
    guides.clear();
    globalScript.clear();
    noFloat = false;
    target = TargetProfile();
    boardFile.clear();
    m_undo.clear();
    m_modified = false;
    m_undo.setClean();
    emit opened();
    emit changed();
}

const QStringList &DisplayConfig::styles()
{
    static const QStringList names{ "dark", "light", "mono", "mui-light", "mui-dark" };
    return names;
}

QString DisplayConfig::styleFunction() const
{
    return QStringLiteral("mui_style_") + QString(styles().contains(style) ? style : styles().first()).replace('-', '_');
}

bool Project::isModified() const
{
    if (m_modified) return true;
    for (const QString &s : screens + templates)
        if (screenText.value(s) != m_savedText.value(s)) return true;
    return false;
}

QString Project::blankScreen() { return XmlIO::writeFragment(std::make_unique<Node>(QStringLiteral("mui")).get(), 0); }

QString Project::blankTemplate()
{
    const XmlResult r = XmlIO::parse(QStringLiteral("<mui><panel x=\"0\" y=\"0\" w=\"200\" h=\"40\"/></mui>"));
    return r.ok() ? XmlIO::writeFragment(r.root.get(), 0) : blankScreen();
}

QString Project::templateNameProblem(const QString &name) const
{
    if (!isIdentifier(name)) return QObject::tr("A template name is one word of letters, digits, and underscores, and doesn't start with a digit.");
    if (templates.contains(templateKey(name))) return QObject::tr("A template with this name already exists.");
    return QString();
}

QString Project::screenXml(const QString &name) const
{
    const XmlResult r = XmlIO::parse(screenText.value(name, blankScreen()));
    if (!r.ok()) return screenText.value(name);              // whoever reads it says what is wrong
    return XmlIO::write(r.root.get(), { display.width, display.height, display.format });
}

QString Project::freeScreenName(const QString &base) const
{
    QString name = base;
    for (int n = 2; screens.contains(name, Qt::CaseInsensitive); ++n) name = base + QString::number(n);
    return name;
}

bool Project::retarget(Node *root, const QString &from, const QString &to)
{
    bool found = false;
    if (root->isElement())
        for (Attr &a : root->attrs)
            if (a.name == QLatin1String("goto") && a.value == from) {
                a.value = to;
                found = true;
            }
    for (Node *c : root->children) found = retarget(c, from, to) || found;
    return found;
}

void Project::applyRename(const QString &from, const QString &to)
{
    collect();
    QStringList &list = isTemplate(from) ? templates : screens;
    const int at = list.indexOf(from);
    if (at < 0) return;
    list[at] = to;
    screenText.insert(to, screenText.take(from));
    if (guides.contains(from)) guides.insert(to, guides.take(from));
    for (QString &text : screenText) {
        XmlResult r = XmlIO::parse(text);
        if (r.ok() && retarget(r.root.get(), from, to)) text = XmlIO::writeFragment(r.root.get(), 0);
    }
    emit screenRenamed(from, to);
    emit changed();
}

class RenameScreenCommand : public QUndoCommand {
public:
    RenameScreenCommand(Project *p, const QString &from, const QString &to) : m_p(p), m_from(from), m_to(to)
    {
        setText(Project::isTemplate(from) ? QObject::tr("Rename template") : QObject::tr("Rename screen"));
    }
    void redo() override { m_p->applyRename(m_from, m_to); }
    void undo() override { m_p->applyRename(m_to, m_from); }

private:
    Project *m_p;
    QString m_from, m_to;
};

void Project::renameScreen(const QString &from, const QString &to) { m_undo.push(new RenameScreenCommand(this, from, to)); }

bool Project::inlineScreenFiles(QString *error)
{
    QStringList names;
    QHash<QString, QString> text;
    QMap<QString, QList<ScreenGuide>> lines;
    for (const QString &entry : std::as_const(screens)) {
        QString name = entry;
        // Such a project lists a file name, with a suffix, and holds no screen under it.
        if (!screenText.contains(entry) && !QFileInfo(entry).suffix().isEmpty()) {
            QFile f(resolve(entry));
            if (!f.open(QIODevice::ReadOnly)) {
                if (error) *error = QObject::tr("Couldn't read the screen file %1: %2").arg(entry, f.errorString());
                return false;
            }
            const XmlResult r = XmlIO::parse(QString::fromUtf8(f.readAll()));
            if (!r.ok()) {
                if (error) *error = QObject::tr("%1, line %2: %3").arg(entry).arg(r.errorLine).arg(r.error);
                return false;
            }
            const QString base = QFileInfo(entry).completeBaseName();
            name = base;
            for (int n = 2; names.contains(name, Qt::CaseInsensitive); ++n) name = base + QString::number(n);
            text.insert(name, XmlIO::writeFragment(r.root.get(), 0));
        } else {
            text.insert(name, screenText.value(entry, blankScreen()));
        }
        names << name;
        if (guides.contains(entry)) lines.insert(name, guides.value(entry));
    }
    for (const QString &t : std::as_const(templates)) text.insert(t, screenText.value(t));
    screens = names;
    screenText = text;
    guides = lines;
    return true;
}

QString Project::toXml(const Project &p)
{
    QString o;
    o += QStringLiteral("<muiproj name=\"%1\" output=\"%2\">\n").arg(esc(p.m_name), esc(p.outputDir));
    o += QStringLiteral("  <display width=\"%1\" height=\"%2\" format=\"%3\"%4/>\n")
             .arg(p.display.width).arg(p.display.height).arg(p.display.format,
                  (p.display.swapBytes ? QStringLiteral(" swap-bytes=\"true\"") : QString()) +
                  (p.display.style == "dark" ? QString() : QStringLiteral(" style=\"%1\"").arg(esc(p.display.style))));
    if (p.noFloat || p.target.memProfile != QLatin1String("standard") || !p.target.memMode.isEmpty() || !p.target.memSize.isEmpty() || !p.target.isFull() || (!p.target.preset.isEmpty() && p.target.preset != QLatin1String("full"))) {
        o += QStringLiteral("  <target%1%2").arg(p.noFloat ? QStringLiteral(" float=\"false\"") : QString(),
                                                p.target.preset.isEmpty() ? QString() : QStringLiteral(" preset=\"%1\"").arg(esc(p.target.preset)));
        if (p.target.memProfile != QLatin1String("standard")) o += QStringLiteral(" memory-profile=\"%1\"").arg(esc(p.target.memProfile));
        QStringList tags(p.target.offTags.begin(), p.target.offTags.end()), switches(p.target.offSwitches.begin(), p.target.offSwitches.end());
        tags.sort();
        switches.sort();
        if (p.target.isFull() && p.target.memMode.isEmpty() && p.target.memSize.isEmpty()) {
            o += QStringLiteral("/>\n");
        } else {
            o += QStringLiteral(">\n");
            for (const QString &t : std::as_const(tags)) o += QStringLiteral("    <off tag=\"%1\"/>\n").arg(esc(t));
            for (const QString &s : std::as_const(switches)) o += QStringLiteral("    <off switch=\"%1\"/>\n").arg(esc(s));
            for (auto it = p.target.limits.begin(); it != p.target.limits.end(); ++it)
                o += QStringLiteral("    <limit name=\"%1\" value=\"%2\"/>\n").arg(esc(it.key())).arg(it.value());
            QStringList features = p.target.memMode.keys();
            for (const QString &f : p.target.memSize.keys()) if (!features.contains(f)) features << f;
            features.sort();
            for (const QString &f : std::as_const(features))
                o += QStringLiteral("    <mem feature=\"%1\"%2%3/>\n").arg(esc(f), p.target.memMode.contains(f) ? QStringLiteral(" mode=\"%1\"").arg(esc(p.target.memMode.value(f))) : QString(),
                                                                     p.target.memSize.value(f) > 0 ? QStringLiteral(" size=\"%1\"").arg(p.target.memSize.value(f)) : QString());
            o += QStringLiteral("  </target>\n");
        }
    }
    for (const MemoryRegion &m : p.memories)
        o += QStringLiteral("  <memory name=\"%1\" kind=\"%2\" base=\"%3\" size=\"%4\" align=\"%5\"/>\n")
                 .arg(esc(m.name), m.kind == MemoryRegion::Kind::Mapped ? "mapped" : "external", hex(m.base))
                 .arg(m.size).arg(m.align);
    for (const QString &s : p.screens) {
        o += QStringLiteral("  <screen name=\"%1\">\n").arg(esc(s));
        for (const ScreenGuide &sg : p.guides.value(s)) o += QStringLiteral("    <guide %1=\"%2\"/>\n").arg(sg.vertical ? "x" : "y").arg(sg.pos);
        const XmlResult r = XmlIO::parse(p.screenText.value(s, blankScreen()));
        o += r.ok() ? XmlIO::writeFragment(r.root.get(), 2) : XmlIO::writeFragment(std::make_unique<Node>(QStringLiteral("mui")).get(), 2);
        o += QStringLiteral("  </screen>\n");
    }
    for (const QString &t : p.templates) {
        o += QStringLiteral("  <template name=\"%1\">\n").arg(esc(templateName(t)));
        for (const ScreenGuide &sg : p.guides.value(t)) o += QStringLiteral("    <guide %1=\"%2\"/>\n").arg(sg.vertical ? "x" : "y").arg(sg.pos);
        const XmlResult r = XmlIO::parse(p.screenText.value(t, blankTemplate()));
        o += r.ok() ? XmlIO::writeFragment(r.root.get(), 2) : XmlIO::writeFragment(std::make_unique<Node>(QStringLiteral("mui")).get(), 2);
        o += QStringLiteral("  </template>\n");
    }
    QString bundle;
    if (p.bundle.split) bundle += QStringLiteral(" split=\"true\"");
    if (!p.bundle.memory.isEmpty()) bundle += QStringLiteral(" memory=\"%1\"").arg(esc(p.bundle.memory));
    for (int i = 0; i < 5; ++i)
        if (!p.bundle.sectionMemory[i].isEmpty())
            bundle += QStringLiteral(" %1=\"%2\"").arg(QLatin1String(kBundleSections[i]), esc(p.bundle.sectionMemory[i]));
    if (!bundle.isEmpty()) o += QStringLiteral("  <bundle%1/>\n").arg(bundle);
    if (!p.globalScript.isEmpty() || !p.boardFile.isEmpty()) {
        o += QStringLiteral("  <scripts");
        if (!p.globalScript.isEmpty()) o += QStringLiteral(" global=\"%1\"").arg(esc(p.globalScript));
        if (!p.boardFile.isEmpty()) o += QStringLiteral(" board=\"%1\"").arg(esc(p.boardFile));
        o += QStringLiteral("/>\n");
    }
    for (const Resource &r : p.resources) {
        o += QStringLiteral("  <resource name=\"%1\" kind=\"%2\" src=\"%3\" memory=\"%4\"")
                 .arg(esc(r.name), r.kind == Resource::Kind::Image ? "image" : r.kind == Resource::Kind::Font ? "font" : "data", esc(r.source), esc(r.memory));
        if (r.kind == Resource::Kind::Image) {
            o += QStringLiteral(" type=\"%1\"%2").arg(r.imageType, r.rle ? QStringLiteral(" rle=\"true\"") : QString());
        } else if (r.kind == Resource::Kind::Font) {
            o += QStringLiteral(" size=\"%1\" bpp=\"%2\" ranges=\"%3\"%4")
                     .arg(r.fontSize).arg(r.bpp).arg(esc(r.ranges), r.kerning ? QStringLiteral(" kerning=\"true\"") : QString());
        }
        o += QStringLiteral("/>\n");
    }
    o += QStringLiteral("</muiproj>\n");
    return o;
}

bool Project::save(QString *error)
{
    collect();
    QSaveFile f(m_path);
    if (!f.open(QIODevice::WriteOnly) || (f.write(toXml(*this).toUtf8()), !f.commit())) {
        if (error) *error = f.errorString();
        return false;
    }
    m_modified = false;
    m_savedText = screenText;
    m_undo.setClean();
    emit changed();
    return true;
}

bool Project::load(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = f.errorString();
        return false;
    }
    XmlResult r = XmlIO::parse(QString::fromUtf8(f.readAll()));
    if (!r.ok() || r.root->tag != QLatin1String("muiproj")) {
        if (error) *error = r.ok() ? QObject::tr("This isn't a Studio project file.")
                                   : QObject::tr("Line %1: %2").arg(r.errorLine).arg(r.error);
        return false;
    }
    // An older project lists a file for each screen. Read them all before anything changes, so that one that is missing
    // leaves the open project as it is.
    for (const Node *n : r.root->children) {
        if (!n->isElement() || n->tag != "screen" || !n->has("src")) continue;
        QFile s(QFileInfo(path).absoluteDir().filePath(n->attr("src")));
        if (!s.open(QIODevice::ReadOnly) || !XmlIO::parse(QString::fromUtf8(s.readAll())).ok()) {
            if (error) *error = QObject::tr("Couldn't read the screen file %1.").arg(n->attr("src"));
            return false;
        }
    }
    m_path = path;
    m_name = r.root->attr("name");
    outputDir = r.root->attr("output", "build");
    display = DisplayConfig();
    bundle = BundleSettings();
    memories.clear();
    resources.clear();
    screens.clear();
    templates.clear();
    screenText.clear();
    m_savedText.clear();
    guides.clear();
    globalScript.clear();
    noFloat = false;
    target = TargetProfile();
    boardFile.clear();
    for (const Node *n : r.root->children) {
        if (!n->isElement()) continue;
        if (n->tag == "scripts") {
            globalScript = n->attr("global");
            boardFile = n->attr("board");
        } else if (n->tag == "bundle") {
            bundle.split = n->attr("split") == "true";
            bundle.memory = n->attr("memory");
            for (int i = 0; i < 5; ++i) bundle.sectionMemory[i] = n->attr(QLatin1String(kBundleSections[i]));
        } else if (n->tag == "display") {
            display.width = n->attr("width", "320").toInt();
            display.height = n->attr("height", "240").toInt();
            display.format = n->attr("format", "rgb565");
            display.swapBytes = n->attr("swap-bytes") == "true";
            display.style = n->attr("style", "dark");
        } else if (n->tag == "target") {
            noFloat = n->attr("float") == "false";
            target.preset = n->attr("preset");
            // An old project has Pool, Heap, or Arena: it opens as the closest profile, and the build report says so.
            if (n->has("memory")) {
                target.legacyMemory = n->attr("memory");
                target.memProfile = Targets::profileOfLegacyMemory(target.legacyMemory);
            } else {
                target.memProfile = n->attr("memory-profile", "standard");
            }
            if (n->attr("memory-size").toInt() > 0) target.memSize.insert("screen", n->attr("memory-size").toInt());
            if (n->attr("image-work").toInt() > 0) target.memSize.insert("image", n->attr("image-work").toInt());
            for (const Node *c : n->children) {
                if (c->tag == "off" && c->has("tag")) target.offTags.insert(c->attr("tag"));
                else if (c->tag == "off" && c->has("switch")) target.offSwitches.insert(c->attr("switch"));
                else if (c->tag == "mem" && c->has("feature")) {
                    if (c->has("mode")) target.memMode.insert(c->attr("feature"), c->attr("mode") == "alloc" ? "alloc" : "static");
                    if (c->attr("size").toInt() > 0) target.memSize.insert(c->attr("feature"), c->attr("size").toInt());
                } else if (c->tag == "limit" && c->has("name")) target.limits.insert(c->attr("name"), c->attr("value").toInt());
            }
        } else if (n->tag == "memory") {
            MemoryRegion m;
            m.name = n->attr("name");
            m.kind = n->attr("kind") == "mapped" ? MemoryRegion::Kind::Mapped : MemoryRegion::Kind::External;
            m.base = parseNumber(n->attr("base"), 0);
            m.size = parseNumber(n->attr("size"), 0);
            m.align = qMax<quint32>(1, parseNumber(n->attr("align"), 4));
            memories.append(m);
        } else if (n->tag == "screen" || n->tag == "template") {
            const bool isScreen = n->tag == "screen";
            const QString key = !isScreen ? templateKey(n->attr("name")) : n->has("src") ? n->attr("src") : n->attr("name");
            (isScreen ? screens : templates) << key;
            for (const Node *g : n->children) {
                if (!g->isElement() || g->tag != "guide") continue;
                bool ok = false;
                ScreenGuide sg;
                sg.vertical = g->has("x");
                sg.pos = g->attr(sg.vertical ? "x" : "y").toInt(&ok);
                if (ok) guides[key] << sg;
            }
            for (const Node *c : n->children)
                if (c->isElement() && c->tag == "mui") screenText.insert(key, XmlIO::writeFragment(c, 0));
        } else if (n->tag == "resource") {
            Resource res;
            res.name = n->attr("name");
            res.kind = n->attr("kind") == "font" ? Resource::Kind::Font : n->attr("kind") == "data" ? Resource::Kind::Data : Resource::Kind::Image;
            res.source = n->attr("src");
            res.memory = n->attr("memory");
            res.imageType = n->attr("type", "native");
            res.rle = n->attr("rle") == "true";
            res.fontSize = n->attr("size", "14").toInt();
            res.bpp = n->attr("bpp", "4").toInt();
            res.ranges = n->attr("ranges", "ascii");
            res.kerning = n->attr("kerning") == "true";
            resources.append(res);
        }
    }
    if (!inlineScreenFiles(error)) return false;
    m_modified = false;
    m_savedText = screenText;
    m_undo.clear();
    emit opened();
    emit changed();
    return true;
}

Resource::Kind Project::kindOf(const QString &file)
{
    const QString ext = QFileInfo(file).suffix().toLower();
    if (ext == QLatin1String("ttf") || ext == QLatin1String("otf")) return Resource::Kind::Font;
    return ext == QLatin1String("png") ? Resource::Kind::Image : Resource::Kind::Data;
}

QList<QByteArray> Project::dataNames() const
{
    QList<QByteArray> out;
    for (const Resource &r : resources)
        if (r.kind == Resource::Kind::Data) out << r.name.toUtf8();
    return out;
}

static QString sameFileKey(const QString &path)
{
    const QString p = QDir::cleanPath(path);
#ifdef Q_OS_WIN
    return p.toLower();
#else
    return p;
#endif
}

QStringList Project::assetFiles() const
{
    QStringList out;
    if (m_path.isEmpty()) return out;
    QDirIterator it(resolve(QStringLiteral("assets")), QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString file = it.next();
        const QString name = it.fileName();
        if (name.startsWith(QLatin1Char('.')) || name.compare(QLatin1String("Thumbs.db"), Qt::CaseInsensitive) == 0
            || name.compare(QLatin1String("desktop.ini"), Qt::CaseInsensitive) == 0)
            continue;
        out << relativeTo(file);
    }
    out.sort(Qt::CaseInsensitive);
    return out;
}

QStringList Project::unconfiguredAssets() const
{
    QSet<QString> used;
    for (const Resource &r : resources) used.insert(sameFileKey(resolve(r.source)));
    QStringList out = assetFiles();
    out.removeIf([&](const QString &f) { return used.contains(sameFileKey(resolve(f))); });
    return out;
}

QString Project::assetsWarning() const
{
    const QStringList files = unconfiguredAssets();
    if (files.isEmpty()) return QString();
    return QObject::tr("These files aren't set up, so they aren't in the build: %1. Double-click one in the Project Explorer to set it up.")
        .arg(files.join(QStringLiteral(", ")));
}

QString Project::importAsset(const QString &file, QString *error)
{
    const QFileInfo from(resolve(file));
    const QString folder = resolve(QStringLiteral("assets"));
    if (sameFileKey(from.absoluteFilePath()).startsWith(sameFileKey(folder) + QLatin1Char('/')))
        return relativeTo(from.absoluteFilePath());
    QFile source(from.absoluteFilePath());
    if (!source.open(QIODevice::ReadOnly) || !QDir().mkpath(folder)) {
        if (error) *error = QObject::tr("Couldn't copy %1 into the assets folder.").arg(QDir::toNativeSeparators(from.absoluteFilePath()));
        return QString();
    }
    const QByteArray data = source.readAll();
    const QString suffix = from.suffix().isEmpty() ? QString() : QLatin1Char('.') + from.suffix();
    const QString base = from.fileName().chopped(suffix.size());
    for (int n = 1;; ++n) {
        const QString name = n == 1 ? from.fileName() : QStringLiteral("%1_%2%3").arg(base).arg(n).arg(suffix);
        QFile to(QDir(folder).filePath(name));
        if (to.exists()) {
            if (to.open(QIODevice::ReadOnly) && to.readAll() == data) return relativeTo(to.fileName());
            continue;
        }
        if (!to.open(QIODevice::WriteOnly) || to.write(data) != data.size() || !to.flush()) {
            to.remove();
            if (error) *error = QObject::tr("Couldn't write %1.").arg(QDir::toNativeSeparators(to.fileName()));
            return QString();
        }
        return relativeTo(to.fileName());
    }
}

QStringList Project::validate() const
{
    QStringList p;
    if (display.width < 8 || display.height < 8) p << QObject::tr("The display size is too small.");
    for (const QString &t : templates) {
        const XmlResult r = XmlIO::parse(screenText.value(t));
        if (!r.ok()) continue;
        int roots = 0;
        for (const Node *c : r.root->children)
            if (c->isElement() && c->tag != QLatin1String("script") && c->tag != QLatin1String("style")) ++roots;
        if (roots != 1) p << QObject::tr("The template “%1” needs exactly one top element, such as a panel that holds the others.").arg(templateName(t));
    }
    QSet<QString> names;
    for (const MemoryRegion &m : memories) {
        if (!isIdentifier(m.name)) p << QObject::tr("The memory name “%1” isn't a valid C identifier.").arg(m.name);
        if (names.contains(m.name)) p << QObject::tr("There are two memories called “%1”.").arg(m.name);
        names.insert(m.name);
        if (m.size == 0) p << QObject::tr("The memory “%1” has no size.").arg(m.name);
        if (m.align == 0 || (m.align & (m.align - 1))) p << QObject::tr("The alignment of “%1” must be a power of two.").arg(m.name);
    }
    for (int i = 0; i < memories.size(); ++i)
        for (int j = i + 1; j < memories.size(); ++j) {
            const MemoryRegion &a = memories[i], &b = memories[j];
            if (qint64(a.base) < qint64(b.base) + b.size && qint64(b.base) < qint64(a.base) + a.size)
                p << QObject::tr("The memories “%1” and “%2” overlap.").arg(a.name, b.name);
        }
    for (const QString &m : { bundle.memory, bundle.sectionMemory[0], bundle.sectionMemory[1], bundle.sectionMemory[2], bundle.sectionMemory[3], bundle.sectionMemory[4] })
        if (!m.isEmpty() && !memory(m)) p << QObject::tr("The bundle is in a memory that doesn't exist: %1").arg(m);
    QSet<QString> res;
    for (const Resource &r : resources) {
        if (!isIdentifier(r.name)) p << QObject::tr("The resource name “%1” isn't a valid C identifier.").arg(r.name);
        if (res.contains(r.name.toLower())) p << QObject::tr("There are two resources called “%1”.").arg(r.name);
        res.insert(r.name.toLower());
        if (!memory(r.memory)) p << QObject::tr("The resource “%1” is in a memory that doesn't exist.").arg(r.name);
        if (r.source.isEmpty() || !QFileInfo::exists(resolve(r.source)))
            p << QObject::tr("The file for “%1” is missing: %2").arg(r.name, r.source);
        if (r.kind == Resource::Kind::Font && (r.fontSize < 4 || r.fontSize > 200 || (r.bpp != 1 && r.bpp != 2 && r.bpp != 4 && r.bpp != 8)))
            p << QObject::tr("The font “%1” needs a size from 4 to 200 and 1, 2, 4 or 8 bits per pixel.").arg(r.name);
    }
    return p;
}
