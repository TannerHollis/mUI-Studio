#include "core/PoolEstimate.h"

#include <QHash>
#include <QObject>
#include <algorithm>
#include <functional>

#include "core/Document.h"
#include "core/Project.h"
#include "core/ScriptStarter.h"
#include "core/StyleRules.h"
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

PoolEstimate estimate(const Project &project)
{
    PoolEstimate out;
    const int bits = [&] {
        const QString f = project.display.format;
        return f == "argb8888" ? 32 : f == "rgb888" ? 24 : f == "rgb565" ? 16 : f == "gray8" ? 8 : f == "gray4" ? 4 : 1;
    }();
    out.stride = (project.display.width * bits + 7) / 8;
    out.bandPerLine = out.stride;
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
                if (n->tag == QLatin1String("image")) out.imageRow = out.stride;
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
        if (page.templ && out.copyBytes == 0) {
            // The copy has the elements of the template, and the runtime counts its page without the document and the root.
            out.copyBytes = std::max(0, page.bytes - block(24) - block(48));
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

int PoolEstimate::exported(int bandLines, int storage) const
{
    int sum = 0;
    for (const Page &p : pages)
        if (!p.templ) sum += p.bytes;
    const int fixed = Pool::block(stride * bandLines) + (storage > 0 ? Pool::block(storage & ~7) : 0);
    const int images = imageRow > 0 ? 2 * Pool::block(std::max(stride, 4 * 320)) : 0;     // the work buffer of an image that is scaled or compressed
    return (fixed + sum + images + (sum + fixed) / 4 + 255) & ~7;
}

int PoolEstimate::total(int lines, bool doubleBuffer, int storage) const
{
    const int band = Pool::block(stride * lines) * (doubleBuffer ? 2 : 1);
    return band + (storage > 0 ? Pool::block(storage & ~7) : 0) + largestBytes;
}

QStringList PoolEstimate::describe(int bandLines, const QString &memory) const
{
    QStringList out;
    if (pages.isEmpty()) return out;
    if (memory == QLatin1String("stdlib")) {
        out << QObject::tr("Memory: the standard malloc() and free() (MUI_CFG_STDLIB_ALLOC=1). There is no pool to size. The largest screen needs about %1 bytes from the heap, plus 4 bytes for each block (8 on a 64-bit host).").arg(largestBytes);
        return out;
    }
    if (memory == QLatin1String("custom")) {
        out << QObject::tr("Memory: your own allocator, from mui_set_allocator() or mui_rt_set_heap(). There is no pool to size. The largest screen needs about %1 bytes from your heap, plus 4 bytes for each block (8 on a 64-bit host).").arg(largestBytes);
        return out;
    }
    out << QObject::tr("The pool (mui_rt_set_pool) for a 32-bit board, in bytes:");
    out << QObject::tr("  Largest screen: %1 needs %2 (%3 elements). Only one screen is loaded at a time, so this one counts, not the sum.")
               .arg(largestPage).arg(largestBytes).arg([&] { for (const Page &p : pages) if (p.key == largestPage) return p.elements; return 0; }());
    out << QObject::tr("  Display band: %1 bytes a line, so %2 for a band of %3 lines, and twice that with double buffering. None with a framebuffer.")
               .arg(stride).arg(Pool::block(stride * bandLines)).arg(bandLines);
    out << QObject::tr("  Storage buffer: a block of the buffer size that you give mui_storage_init(), rounded down to 8, if the bundle is in external storage.");
    out << QObject::tr("  Pool for the largest screen and a band of %1 lines: about %2 bytes, plus the storage buffer.").arg(bandLines).arg(total(bandLines, false, 0));
    if (copyBytes > 0)
        out << QObject::tr("  Each copy of the template %1 that a script adds takes about %2 bytes more, so add that for each copy that can exist at once.").arg(copyName).arg(copyBytes);
    else
        out << QObject::tr("  No template adds copies to the pool.");
    if (imageRow > 0)
        out << QObject::tr("  An image that is scaled or compressed draws with a work buffer of one row: add about %1 bytes (twice, until the library takes it from the pool no more).").arg(2 * Pool::block(imageRow));
    out << QObject::tr("  The loader reads up to %1 bytes of strings of one element at a time.").arg(window);
    if (scripts) out << QObject::tr("  The script VM takes %1 bytes of its own, and the script memory is the size that you give mui_rt_sc_config_t.").arg(vmBytes);
    return out;
}
