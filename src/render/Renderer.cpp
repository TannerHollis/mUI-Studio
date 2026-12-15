#include "render/Renderer.h"

#include <cstring>

#include "core/XmlIO.h"
#include "render/Quantizer.h"

extern "C" {
#include "mgui/mg_rt.h"
extern const uint8_t studio_font[];
}

namespace {

const mg_font_t g_font = MG_FONT_MEM(studio_font);

// A picture that stands in for every image, so that the load never fails because
// of one. It is a checker with a cross, which is plainly not a real picture.
// The layout is the image asset of docs/ASSETS.md: the 12-byte prefix, the
// 28-byte header, and 32-bit ARGB pixels.
constexpr int kPlaceholderSide = 48;
uint8_t g_placeholderData[28 + kPlaceholderSide * kPlaceholderSide * 4];
const mg_image_t g_placeholder = MG_IMAGE_MEM(g_placeholderData);

uint32_t crc32(const uint8_t *p, size_t n)
{
    uint32_t crc = ~0u;
    while (n--) {
        crc ^= *p++;
        for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

void put16(uint8_t *p, uint32_t v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); }
void put32(uint8_t *p, uint32_t v) { put16(p, v); put16(p + 2, v >> 16); }

void buildPlaceholder()
{
    uint8_t *h = g_placeholderData;
    std::memset(h, 0, sizeof g_placeholderData);
    const uint32_t payload = kPlaceholderSide * kPlaceholderSide * 4;
    h[0] = 'M'; h[1] = 'I'; h[2] = 1;
    put32(h + 4, sizeof g_placeholderData);
    h[12] = 32;                                     // MG_IMG_ARGB
    put16(h + 14, kPlaceholderSide);
    put16(h + 16, kPlaceholderSide);
    put32(h + 24, payload);
    for (int y = 0; y < kPlaceholderSide; ++y)
        for (int x = 0; x < kPlaceholderSide; ++x) {
            const bool cross = x == y || x == kPlaceholderSide - 1 - y;
            const bool edge = x == 0 || y == 0 || x == kPlaceholderSide - 1 || y == kPlaceholderSide - 1;
            const bool dark = ((x / 6) + (y / 6)) % 2 == 0;
            const uint32_t argb = (cross || edge) ? 0xFFE0A030u : dark ? 0xFF6A6A72u : 0xFF8E8E98u;
            put32(h + 28 + (y * kPlaceholderSide + x) * 4, argb);
        }
    put32(h + 8, crc32(h + 12, sizeof g_placeholderData - 12));
}

const void *resolve(char kind, const char *, void *)
{
    if (kind == 'f') return &g_font;
    if (kind == 'i') {
        static const bool built = (buildPlaceholder(), true);
        (void)built;
        return &g_placeholder;
    }
    return nullptr;
}

const mg_rt_tag_t *const g_tags[] = {
    &mg_rt_tag_mgui,    &mg_rt_tag_panel,    &mg_rt_tag_label,    &mg_rt_tag_button,
    &mg_rt_tag_checkbox, &mg_rt_tag_toggle,  &mg_rt_tag_slider,   &mg_rt_tag_progress,
    &mg_rt_tag_separator, &mg_rt_tag_textfield, &mg_rt_tag_image,
    &mg_rt_tag_tabview, &mg_rt_tag_tab, &mg_rt_tag_keyboard, &mg_rt_tag_dialog,
};

void flushNothing(void *, const mg_rect_t *, const uint8_t *, uint32_t) {}

// Writes the tree the way the runtime reads it, with the element's uid as its
// id, so that each one can be found again after the load.
void serialize(QString &out, const Node *n)
{
    if (!n->isElement()) return;
    out += QLatin1Char('<') + n->tag;
    out += QStringLiteral(" id=\"u%1\"").arg(n->uid);
    for (const Attr &a : n->attrs) {
        if (a.name == QLatin1String("id")) continue;
        QString v = a.value;
        v.replace('&', "&amp;").replace('<', "&lt;").replace('"', "&quot;");
        out += QLatin1Char(' ') + a.name + QLatin1String("=\"") + v + QLatin1Char('"');
    }
    out += QLatin1Char('>');
    QString text = n->text;
    text.replace('&', "&amp;").replace('<', "&lt;");
    if (n->cdata) out += QLatin1String("<![CDATA[") + n->text + QLatin1String("]]>");
    else out += text;
    for (const Node *c : n->children) serialize(out, c);
    out += QLatin1String("</") + n->tag + QLatin1Char('>');
}

void collect(const Node *n, mg_rt_doc_t *doc, QHash<quint64, QRect> &rects)
{
    if (!n->isElement()) return;
    if (mg_obj_t *o = mg_rt_find(doc, QByteArray("u" + QByteArray::number(n->uid)).constData())) {
        const mg_rect_t r = mg_obj_screen_rect(o);
        rects.insert(n->uid, QRect(r.x, r.y, r.w, r.h));
    }
    for (const Node *c : n->children) collect(c, doc, rects);
}

}  // namespace

Renderer &Renderer::instance()
{
    static Renderer r;
    return r;
}

bool Renderer::prepare(int w, int h)
{
    if (m_ready && w == m_w && h == m_h) return true;
    if (m_ready) mg_deinit();
    m_ready = false;
    m_frame = QImage(w, h, QImage::Format_ARGB32);
    m_frame.fill(0);

    mg_display_t d;
    std::memset(&d, 0, sizeof d);
    d.width = int16_t(w);
    d.height = int16_t(h);
    d.band_lines = 1;
    d.flush = flushNothing;
    d.framebuffer = m_frame.bits();
    if (!mg_init(&d)) return false;
    mg_style_dark();
    mg_style()->font = &g_font;
    mg_rt_register(g_tags, uint8_t(sizeof g_tags / sizeof g_tags[0]));
    mg_rt_set_resolver(resolve, nullptr);
    mg_rt_set_preview(true);       // draw every dialog open, so you can design it
    m_w = w;
    m_h = h;
    m_ready = true;
    return true;
}

RenderResult Renderer::render(const Document &doc)
{
    RenderResult out;
    const DeviceSettings &dev = doc.device();
    if (!prepare(dev.width, dev.height)) {
        out.problems << QObject::tr("The renderer could not start.");
        out.image = QImage(dev.width, dev.height, QImage::Format_ARGB32);
        out.image.fill(Qt::black);
        return out;
    }

    QString xml;
    serialize(xml, doc.root());
    const QByteArray utf8 = xml.toUtf8();

    mg_rt_error_t err;
    std::memset(&err, 0, sizeof err);
    mg_rt_doc_t *loaded = mg_rt_load(mg_screen(), utf8.constData(), size_t(utf8.size()), &err);
    if (!loaded) out.problems << QString::fromUtf8(mg_rt_error_text(&err));

    mg_obj_set_size(mg_screen(), int16_t(m_w), int16_t(m_h));
    mg_invalidate_all();
    mg_refresh();

    if (loaded) {
        if (err.status != MG_RT_OK) out.problems << QString::fromUtf8(mg_rt_error_text(&err));
        collect(doc.root(), loaded, out.rects);
    }

    out.image = m_frame.copy();
    // The renderer writes alpha 0 for untouched pixels in some formats; show them as opaque.
    out.image.reinterpretAsFormat(QImage::Format_RGB32);
    out.image = out.image.convertToFormat(QImage::Format_RGB32);
    Quantizer::apply(out.image, dev.format);

    if (loaded) mg_rt_unload(loaded);
    return out;
}
