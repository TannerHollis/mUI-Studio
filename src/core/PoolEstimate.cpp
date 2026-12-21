// SPDX-License-Identifier: GPL-3.0-only
#include "core/PoolEstimate.h"

#include <QHash>
#include <QImageReader>
#include <QObject>
#include <algorithm>
#include <functional>

#include "core/Document.h"
#include "core/Project.h"
#include "core/ScriptStarter.h"
#include "core/StyleRules.h"
#include "core/TargetProfile.h"
#include "core/XmlIO.h"
#include "mui/mui_bundle.h"

namespace Pool {

int block(int n) { return 4 + ((n + 3) / 4) * 4; }

namespace {

// The bytes of the widget of each tag on a Cortex-M0+, from the runtime's table.
int widgetSize(const QString &tag)
{
    static const QHash<QString, int> sizes = {
        { "mui", 48 }, { "separator", 48 }, { "arc", 60 }, { "button", 56 }, { "chart", 76 }, { "checkbox", 68 }, { "combobox", 64 },
        { "dialog", 52 }, { "row", 56 }, { "column", 56 }, { "grid", 60 }, { "image", 64 }, { "keyboard", 52 }, { "label", 72 },
        { "listbox", 80 }, { "panel", 56 }, { "tab", 56 }, { "progress", 52 }, { "radio", 60 }, { "roller", 72 }, { "scrollbar", 64 },
        { "scrollview", 76 }, { "slider", 56 }, { "spinner", 52 }, { "tabview", 100 }, { "textarea", 92 }, { "textfield", 64 },
        { "toggle", 52 }, { "tooltip", 60 },
    };
    return sizes.value(tag, 48);
}

int utf8(const QString &s) { return int(s.toUtf8().size()); }

QString textOf(const Node *n)
{
    return n->has("text") ? n->attr("text") : n->text.trimmed();
}

int tracks(const QString &list) { return list.trimmed().isEmpty() ? 0 : int(list.count(QLatin1Char(','))) + 1; }

}  // namespace

}  // namespace Pool

int PoolEstimate::imageNeed(int w, const QString &type, bool rle, bool external, int displayBits, int scale)
{
    const auto round8 = [](int n) { return (n + 7) & ~7; };
    int bits = displayBits;
    bool palette = false, nativeAlpha = false;
    if (type == QLatin1String("argb")) bits = 32;
    else if (type == QLatin1String("native-alpha")) nativeAlpha = true;
    else if (type.size() == 2 && (type[0] == QLatin1Char('a') || type[0] == QLatin1Char('p'))) {
        bits = type.mid(1).toInt();
        palette = type[0] == QLatin1Char('p');
    }
    const auto stride = [&](int width) { return (width * displayBits + 7) / 8; };
    const auto row = [&](int width) { return nativeAlpha ? stride(width) + width : (width * bits + 7) / 8; };
    int need = 0;
    if (palette && external) need += round8((1 << std::min(bits, 8)) * 4);
    if (rle) need += round8(type == QLatin1String("native") ? stride(w) : row(w));
    if (scale > 1) need += round8(row((w + 2) * scale));
    return need;
}

namespace Pool {

PoolEstimate estimate(const Project &project)
{
    PoolEstimate out;
    const int bits = [&] {
        const QString f = project.display.format;
        return f == "argb8888" ? 32 : f == "rgb888" ? 24 : f == "rgb565" ? 16 : f == "gray8" ? 8 : f == "gray4" ? 4 : 1;
    }();
    out.stride = (project.display.width * bits + 7) / 8;
    for (const MemoryRegion &m : project.memories) out.external = out.external || m.kind == MemoryRegion::Kind::External;
    // The work buffer of images, from the resources: the largest single image counts, as images draw one at a time.
    for (const Resource &r : project.resources) {
        if (r.kind != Resource::Kind::Image) continue;
        bool external = false;
        for (const MemoryRegion &m : project.memories)
            if (m.name == r.memory) external = m.kind == MemoryRegion::Kind::External;
        const int w = QImageReader(project.resolve(r.source)).size().width();
        const int need = PoolEstimate::imageNeed(w > 0 ? w : 0, r.imageType, r.rle, external, bits, 1);
        if (need > out.imageWork) {
            out.imageWork = need;
            out.imageName = r.name;
        }
    }
    QStringList keys = project.screens;
    keys << project.templates;
    for (const QString &key : std::as_const(keys)) {
        const XmlResult xml = XmlIO::parse(project.screenXml(key));
        if (!xml.ok()) continue;
        QList<StyleRules::Rule> rules;
        for (const Node *c : xml.root->children)
            if (c->tag == QLatin1String("style")) rules << StyleRules::parse(c->text);
        PoolEstimate::Page page;
        page.key = key;
        page.templ = project.templates.contains(key);
        page.bytes = block(24) + block(48);                          // the document and the root
        std::function<void(const Node *)> walk = [&](const Node *n) {
            if (n->tag == QLatin1String("script")) {
                if (n->attr("type") == QLatin1String("muis") && ScriptStarter::hasCode(n->text)) out.scripts = true;
                return;
            }
            if (!n->isElement() || n->tag == QLatin1String("style")) return;
            if (n->tag != QLatin1String("mui")) {
                ++page.elements;
                int b = block(widgetSize(n->tag));
                const QString text = textOf(n);
                if (n->tag == QLatin1String("label") || n->tag == QLatin1String("button")) b += block(utf8(text) + 1);
                if (n->tag == QLatin1String("tab")) b += block(utf8(n->attr("title")) + 1);
                if (n->tag == QLatin1String("checkbox") || n->tag == QLatin1String("radio") || n->tag == QLatin1String("tooltip")) b += block(4 + utf8(text) + 1);
                if (n->has("id")) b += block(12 + utf8(n->attr("id")));
                static const char *const handlers[] = { "onclick", "onchange", "onsubmit", "onchoice" };
                int names = 0;
                bool any = false;
                const char *const handlerSlots[3][2] = { { "onclick", nullptr }, { "onchange", "onchoice" }, { "onsubmit", nullptr } };
                for (const auto &slot : handlerSlots) {
                    QString v = n->attr(QLatin1String(slot[0]));
                    if (v.isEmpty() && slot[1]) v = n->attr(QLatin1String(slot[1]));
                    if (!v.isEmpty()) any = true;
                    names += utf8(v) + 1;
                }
                Q_UNUSED(handlers);
                if (any) b += block(20 + names);
                bool styled = n->has("class");
                for (const char *a : { "bg", "color", "radius", "border", "border-color", "shadow" }) styled = styled || n->has(QLatin1String(a));
                for (const StyleRules::Rule &r : std::as_const(rules)) styled = styled || r.selector == n->tag;
                if (styled) b += block(68);
                if (n->tag == QLatin1String("grid")) {
                    if (const int t = tracks(n->attr("cols"))) b += block(4 + 2 * t);
                    if (const int t = tracks(n->attr("rows"))) b += block(4 + 2 * t);
                }
                if (n->has("items") && (n->tag == QLatin1String("listbox") || n->tag == QLatin1String("combobox") || n->tag == QLatin1String("roller"))) {
                    const QStringList rows = n->attr("items").split(QLatin1Char('|'));
                    int bytes = 0;
                    for (const QString &r : rows) bytes += utf8(r) + 1;
                    b += block(4 + 4 * int(rows.size()) + bytes);
                }
                if (n->tag == QLatin1String("chart")) {
                    const QStringList series = n->attr("values").split(QLatin1Char('|'), Qt::SkipEmptyParts);
                    int points = n->has("points") ? n->attr("points").toInt() : 0;
                    if (!points) for (const QString &s : series) points = std::max(points, int(s.count(QLatin1Char(','))) + 1);
                    b += block(2 * std::max(1, points) * std::max(1, int(series.size())));
                }
                if (n->tag == QLatin1String("textfield") || n->tag == QLatin1String("textarea"))
                    b += block(n->has("capacity") ? n->attr("capacity").toInt() : (n->tag == QLatin1String("textfield") ? 64 : 128));
                if (n->tag == QLatin1String("dialog")) {
                    for (const char *a : { "title", "message" }) b += block(72) + block(utf8(n->attr(QLatin1String(a))) + 1);
                    for (const QString &choice : n->attr("buttons", "OK").split(QLatin1Char(','))) b += block(56) + block(utf8(choice.trimmed()) + 1);
                }
                if (n->tag == QLatin1String("tabview")) {
                    for (const Node *c : n->children)
                        if (c->tag == QLatin1String("tab")) b += block(56) + block(utf8(c->attr("title")) + 1);
                }
                page.bytes += b;
            }
            for (const Node *c : n->children) walk(c);
        };
        walk(xml.root.get());
        out.pages << page;
        // The copy has the elements of the template, without the document and the root. The largest template counts.
        if (page.templ && page.bytes - block(24) - block(48) > out.copyBytes) {
            out.copyBytes = page.bytes - block(24) - block(48);
            out.copyName = key;
        }
        if (!page.templ && page.bytes > out.largestBytes) {
            out.largestBytes = page.bytes;
            out.largestPage = key;
        }
        // The loader's window is in the head of the compiled screen, bytes 12 and 13.
        const QByteArray text = XmlIO::write(xml.root.get(), xml.device).toUtf8();
        uint8_t *compiled = nullptr;
        uint32_t size = 0;
        char error[96];
        if (mui_bundle_compile_screen(text.constData(), size_t(text.size()), &compiled, &size, error)) {
            if (size >= 14) out.window = std::max(out.window, int(compiled[12] | compiled[13] << 8));
            free(compiled);
        }
    }
    return out;
}

}  // namespace Pool

namespace {
constexpr int kCopies = 32;          // UI_COPIES in templates/copies.c
}

int PoolEstimate::need(const QString &feature, bool forExport, int bandLines) const
{
    const auto round8 = [](int n) { return (n + 7) & ~7; };
    if (pages.isEmpty()) return 0;
    if (feature == QLatin1String("screen")) {
        int sum = 0;
        for (const Page &p : pages)
            if (!p.templ) sum += p.bytes;
        // The exported C shows one screen at a time or keeps them all, so it takes the sum, with a margin for the gaps that
        // deleted widgets leave. A bundle loads one page.
        // Scripts add copies of templates at run time, and the exported code holds up to UI_COPIES of them.
        if (scripts) sum += copyBytes * kCopies;
        return forExport ? round8(sum + sum / 4 + 256) : round8(largestBytes + largestBytes / 4 + 256);
    }
    if (feature == QLatin1String("images")) return imageWork > 0 ? round8(imageWork) : 0;
    if (feature == QLatin1String("bands")) return stride * bandLines * (doubleBuffer ? 2 : 1);
    if (feature == QLatin1String("storage")) return external ? 512 : 0;
    return 0;       // "script": mui_bundle_uses() says, from the compiled scripts
}

QStringList PoolEstimate::describe(const TargetProfile &target, int bandLines, bool onePage) const
{
    QStringList out;
    if (pages.isEmpty()) return out;
    if (target.allocate) {
        out << QObject::tr("Memory: your allocator, through `alloc` and `free` of mui_config_t. There is nothing to size. The screens take about %1 bytes.")
                   .arg(need(QStringLiteral("screen"), true, bandLines));
        return out;
    }
    out << QObject::tr("Memory: fixed buffers, for a 32-bit board, in bytes:");
    for (const Targets::MemFeature &f : Targets::memFeatures()) {
        const int needed = need(f.key, !onePage, bandLines), set = Targets::memSizeSet(target, f.key);
        if (needed == 0 && set == 0) continue;
        QString line = QObject::tr("  %1: %2.").arg(f.title).arg(set > 0 ? set : needed);
        if (f.key == QLatin1String("screen"))
            line += QObject::tr(" An estimate from all screens. Read mui_mem_peak() on the board, and set your own size in the Target tab.");
        if (f.key == QLatin1String("bands"))
            line += QObject::tr(" That is %1 lines of %2 bytes, twice for double buffering.").arg(bandLines).arg(stride);
        if (set > 0 && set < needed) line += QObject::tr(" WARNING: your size may be too small: Studio estimates %1.").arg(needed);
        out << line;
        if (f.key == QLatin1String("screen") && copyBytes > 0)
            out << (onePage ? QObject::tr("    Add %1 bytes for each copy of the template %2 that scripts can make at once.").arg(copyBytes).arg(copyName)
                            : QObject::tr("    It has room for %1 copies of the template %2, %3 bytes each. Set a smaller size if your scripts make fewer.").arg(kCopies).arg(copyName).arg(copyBytes));
        if (f.key == QLatin1String("images") && imageWork > 0)
            out << QObject::tr("    The largest image is %1. An image that you scale takes one more row, at its scaled width.").arg(imageName);
    }
    return out;
}
