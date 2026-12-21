// SPDX-License-Identifier: GPL-3.0-only
#include "render/Renderer.h"

#include <cstdlib>
#include <cstring>

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QProcess>
#include <QTimer>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>

#include "core/Exporter.h"
#include "core/XmlIO.h"
#include "render/Quantizer.h"

extern "C" {
#include "mui/mui_bundle.h"
#include "mui/mui_rt.h"
#include "render/canvas565.h"
extern const uint8_t studio_font[];
}

namespace {

const mui_font_t g_font = MUI_FONT_MEM(studio_font);

// A picture that stands in for every image, so that the load never fails because
// of one. It is a checker with a cross, which is plainly not a real picture.
// The layout is the image asset of docs/ASSETS.md: the 12-byte prefix, the
// 28-byte header, and 32-bit ARGB pixels.
constexpr int kPlaceholderSide = 48;
uint8_t g_placeholderData[28 + kPlaceholderSide * kPlaceholderSide * 4];
const mui_image_t g_placeholder = MUI_IMAGE_MEM(g_placeholderData);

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
    h[12] = 32;                                     // MUI_IMG_ARGB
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

// `user` is not null for the 16-bit build of the library.
const void *resolve(char kind, const char *name, void *user)
{
    if (const void *own = Renderer::instance().asset(kind, name, user != nullptr)) return own;
    if (kind == 'f') return &g_font;
    if (kind == 'i') {
        static const bool built = (buildPlaceholder(), true);
        (void)built;
        return &g_placeholder;
    }
    return nullptr;
}

const mui_rt_tag_t *const g_tags[] = {
    &mui_rt_tag_mui,   &mui_rt_tag_panel,   &mui_rt_tag_label,   &mui_rt_tag_button,
    &mui_rt_tag_checkbox, &mui_rt_tag_toggle, &mui_rt_tag_slider,    &mui_rt_tag_progress,
    &mui_rt_tag_separator, &mui_rt_tag_textfield, &mui_rt_tag_image, &mui_rt_tag_row, &mui_rt_tag_column, &mui_rt_tag_grid,
    &mui_rt_tag_tabview, &mui_rt_tag_tab, &mui_rt_tag_keyboard, &mui_rt_tag_dialog,
    &mui_rt_tag_listbox, &mui_rt_tag_scrollview,
    &mui_rt_tag_combobox, &mui_rt_tag_roller, &mui_rt_tag_radio, &mui_rt_tag_textarea, &mui_rt_tag_arc, &mui_rt_tag_spinner,
    &mui_rt_tag_scrollbar, &mui_rt_tag_chart,
};

void flushNothing(void *, const mui_rect_t *, const uint8_t *, uint32_t) {}

// Writes the tree the way the runtime reads it, with the element's uid as its
// id, so that each one can be found again after the load.
void serialize(QString &out, const Node *n)
{
    if (!n->isElement()) return;
    // The canvas never links: an unfinished `for` would stop the whole screen from loading.
    if (n->tag == QLatin1String("tooltip")) return;
    out += QLatin1Char('<') + n->tag;
    out += QStringLiteral(" id=\"u%1\"").arg(n->uid);
    for (const Attr &a : n->attrs) {
        if (a.name == QLatin1String("id") || (a.name == QLatin1String("for") && n->tag == QLatin1String("scrollbar"))) continue;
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

void collect(const Node *n, mui_rt_doc_t *doc, QHash<quint64, QRect> &rects)
{
    if (!n->isElement()) return;
    if (mui_obj_t *o = mui_rt_find(doc, QByteArray("u" + QByteArray::number(n->uid)).constData())) {
        const mui_rect_t r = mui_obj_screen_rect(o);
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
    if (m_ready) mui_deinit();
    m_ready = false;
    m_frame = QImage(w, h, QImage::Format_ARGB32);
    m_frame.fill(0);

    mui_display_t d;
    std::memset(&d, 0, sizeof d);
    d.width = int16_t(w);
    d.height = int16_t(h);
    d.band_lines = 1;
    d.flush = flushNothing;
    d.framebuffer = m_frame.bits();
    if (!mui_init(&d)) return false;
    mui_style_dark();
    mui_style()->font = &g_font;
    mui_rt_register(g_tags, uint8_t(sizeof g_tags / sizeof g_tags[0]));
    mui_rt_set_resolver(resolve, nullptr);
    mui_rt_set_preview(true);      // draw every dialog open, so you can design it
    m_w = w;
    m_h = h;
    m_ready = true;
    return true;
}

RenderResult Renderer::render(const Document &doc)
{
    RenderResult out;
    const DeviceSettings &dev = doc.device();
    m_rgb565 = dev.format == QLatin1String("rgb565");
    out.problems << refreshAssets();
    if (!prepare(dev.width, dev.height)) {
        out.problems << QObject::tr("The renderer could not start.");
        out.image = QImage(dev.width, dev.height, QImage::Format_ARGB32);
        out.image.fill(Qt::black);
        return out;
    }

    // The first font resource is the default font, as in the exported code.
    const mui_font_t *defaultFont = &g_font;
    if (m_project)
        for (const Resource &r : m_project->resources)
            if (r.kind == Resource::Kind::Font) {
                if (const void *f = asset('f', r.name.toUtf8().constData())) { defaultFont = static_cast<const mui_font_t *>(f); break; }
            }
    // The style of the project's screens. A preset keeps the font, which the next line sets anyway.
    const QString style = m_project ? m_project->display.styleFunction() : QString();
    if (style == QLatin1String("mui_style_light")) mui_style_light();
    else if (style == QLatin1String("mui_style_mono")) mui_style_mono();
    else if (style == QLatin1String("mui_style_mui_light")) mui_style_mui_light();
    else if (style == QLatin1String("mui_style_mui_dark")) mui_style_mui_dark();
    else mui_style_dark();
    mui_style()->font = defaultFont;

    QString xml;
    serialize(xml, doc.root());
    const QByteArray utf8 = xml.toUtf8();

    // The same path as a device: compile the screen, then load the compiled form.
    mui_rt_error_t err;
    std::memset(&err, 0, sizeof err);
    mui_rt_doc_t *loaded = nullptr;
    uint8_t *compiled = nullptr;
    uint32_t compiledSize = 0;
    char why[96];
    if (!mui_bundle_compile_screen(utf8.constData(), size_t(utf8.size()), &compiled, &compiledSize, why)) {
        out.problems << QString::fromUtf8(why);
    } else {
        const mui_asset_t screen = MUI_ASSET_MEM(compiled);
        loaded = mui_rt_load_screen(mui_screen(), &screen, compiledSize, &err);
        if (!loaded) out.problems << QString::fromUtf8(mui_rt_error_text(&err));
    }

    mui_obj_set_size(mui_screen(), int16_t(m_w), int16_t(m_h));
    mui_invalidate_all();
    mui_refresh();

    if (loaded) {
        if (err.status != MUI_RT_OK) out.problems << QString::fromUtf8(mui_rt_error_text(&err));
        collect(doc.root(), loaded, out.rects);
    }

    out.image = m_frame.copy();
    // The renderer writes alpha 0 for untouched pixels in some formats; show them as opaque.
    out.image.reinterpretAsFormat(QImage::Format_RGB32);
    out.image = out.image.convertToFormat(QImage::Format_RGB32);
    // A 16-bit device blends in its own format, so the pixels come from the library built for it.
    if (loaded && m_rgb565) {
        const QByteArray name = style.toLatin1();
        const studio_canvas565_t canvas = { m_w, m_h, name.constData(), defaultFont, resolve, this };
        std::vector<uint16_t> pixels(size_t(m_w) * size_t(m_h));
        if (studio_canvas565(&canvas, compiled, compiledSize, pixels.data()))
            out.image = QImage(reinterpret_cast<const uchar *>(pixels.data()), m_w, m_h, m_w * 2, QImage::Format_RGB16)
                            .convertToFormat(QImage::Format_RGB32);
    }
    Quantizer::apply(out.image, dev.format);

    if (loaded) mui_rt_unload(loaded);
    std::free(compiled);
    return out;
}

// ------------------------------------------------------------------- the project's assets

// A resource baked into memory, in the format that the canvas draws. An image of an
// RGB565 project is baked a second time, for the 16-bit build of the library.
struct Renderer::Baked {
    QString name;
    bool font = false;
    bool rgb565 = false;
    QByteArray data;
    mui_font_t fontAsset;
    mui_image_t imageAsset;
};

namespace {

QString cacheDir()
{
    const QString d = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/bake");
    QDir().mkpath(d);
    return d;
}

}  // namespace

const void *Renderer::asset(char kind, const char *name, bool rgb565) const
{
    for (const auto &b : m_baked)
        if ((b->font || b->rgb565 == rgb565) && b->font == (kind == 'f') && b->name == QLatin1String(name))
            return b->font ? static_cast<const void *>(&b->fontAsset) : &b->imageAsset;
    return nullptr;
}

// Everything that decides what the baker writes for a resource: the file, the settings, and the baker.
QString Renderer::resourceKey(const Resource &r) const
{
    const QFileInfo fi(m_project->resolve(r.source));
    const QFileInfo baker(Exporter::bakerPath());
    return QStringLiteral("%1|%2|%3|%4|%5|%6|%7|%8|%9|%10|%11|%12|%13")
        .arg(r.name, fi.absoluteFilePath(), QString::number(fi.lastModified().toMSecsSinceEpoch()), QString::number(fi.size()),
             r.kind == Resource::Kind::Font ? QStringLiteral("font") : QStringLiteral("image"), r.imageType)
        .arg(r.rle).arg(r.fontSize).arg(r.bpp).arg(r.ranges).arg(r.kerning)
        .arg(baker.absoluteFilePath(), QString::number(baker.lastModified().toMSecsSinceEpoch()));
}


// Uses what is ready, and starts baking the rest in the background. It never waits. The canvas
// draws a stand-in for a resource until it is ready, and `assetsChanged` tells it to draw again.
// Returns what went wrong, one line for each resource that couldn't be baked.
QStringList Renderer::refreshAssets()
{
    QStringList problems;
    std::vector<std::shared_ptr<Baked>> next;
    if (m_project && m_project->isOpen()) {
        const QString baker = Exporter::bakerPath();
        const bool haveBaker = QFileInfo::exists(baker);
        if (!m_project->resources.isEmpty() && !haveBaker)
            problems << QObject::tr("The baker isn't there, so the canvas draws stand-ins: %1").arg(baker);
        QSet<QString> wanted;
        for (const Resource &r : m_project->resources) {
            if (!haveBaker) break;
            if (r.kind == Resource::Kind::Data) continue;
            const bool two = r.kind == Resource::Kind::Image && m_rgb565;
            for (int variant = 0; variant < (two ? 2 : 1); ++variant) {
                const bool rgb565 = variant == 1;
                const QString key = resourceKey(r) + (rgb565 ? QStringLiteral("|565") : QString());
                wanted.insert(key);
                if (auto hit = m_cache.value(key)) { next.push_back(hit); continue; }
                if (m_failed.contains(key)) { problems << m_failed.value(key); continue; }
                if (m_pending.contains(key)) continue;
                // The disk keeps what an earlier run baked, so opening a project again doesn't bake again.
                QFile cached(QDir(cacheDir()).filePath(QString::fromLatin1(QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha1).toHex()) + QStringLiteral(".bin")));
                if (cached.open(QIODevice::ReadOnly)) {
                    const QByteArray bytes = cached.readAll();
                    if (!bytes.isEmpty()) {
                        auto b = std::make_shared<Baked>();
                        b->name = r.name;
                        b->font = r.kind == Resource::Kind::Font;
                        b->rgb565 = rgb565;
                        b->data = bytes;
                        const uint8_t *mem = reinterpret_cast<const uint8_t *>(b->data.constData());
                        b->fontAsset = mui_font_t MUI_FONT_MEM(mem);
                        b->imageAsset = mui_image_t MUI_IMAGE_MEM(mem);
                        m_cache.insert(key, b);
                        next.push_back(b);
                        continue;
                    }
                }
                startBake(r, key, baker, rgb565);
            }
        }
        // Forget what the project no longer uses.
        for (auto it = m_cache.begin(); it != m_cache.end();) it = wanted.contains(it.key()) ? std::next(it) : m_cache.erase(it);
        for (auto it = m_failed.begin(); it != m_failed.end();) it = wanted.contains(it.key()) ? std::next(it) : m_failed.erase(it);
    }
    if (next != m_baked) {
        // The old ones stay alive until the next change, because a loaded screen may still point at them.
        m_retired = std::move(m_baked);
        m_baked = std::move(next);
    }
    return problems;
}

void Renderer::startBake(const Resource &r, const QString &key, const QString &baker, bool rgb565)
{
    if (!m_tmp) m_tmp = std::make_unique<QTemporaryDir>();
    const QString stem = QDir(m_tmp->path()).filePath(QStringLiteral("r%1").arg(m_jobs++));
    QStringList args;
    if (r.kind == Resource::Kind::Font) {
        args << "font" << m_project->resolve(r.source) << QString::number(r.fontSize) << QString::number(r.bpp) << r.name
             << stem + ".c" << stem + ".bin" << "--ranges" << r.ranges;
        if (r.kerning) args << "--kern";
    } else {
        // The canvas draws 32-bit pixels and then simulates the device's depth, so a native image is baked as 32-bit.
        args << "image" << m_project->resolve(r.source) << r.imageType << (rgb565 ? "rgb565" : "argb8888") << r.name << stem + ".c" << stem + ".bin";
        if (r.rle) args << "--rle";
    }
    m_pending.insert(key);
    auto *p = new QProcess(this);
    const QString name = r.name;
    const bool font = r.kind == Resource::Kind::Font;
    connect(p, &QProcess::finished, this, [=](int code, QProcess::ExitStatus status) {
        m_pending.remove(key);
        QFile bin(stem + QStringLiteral(".bin"));
        if (status == QProcess::NormalExit && code == 0 && bin.open(QIODevice::ReadOnly)) {
            auto b = std::make_shared<Baked>();
            b->name = name;
            b->font = font;
            b->rgb565 = rgb565;
            b->data = bin.readAll();
            const uint8_t *mem = reinterpret_cast<const uint8_t *>(b->data.constData());
            b->fontAsset = mui_font_t MUI_FONT_MEM(mem);
            b->imageAsset = mui_image_t MUI_IMAGE_MEM(mem);
            m_cache.insert(key, b);
            QFile out(QDir(cacheDir()).filePath(QString::fromLatin1(QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha1).toHex()) + QStringLiteral(".bin")));
            if (out.open(QIODevice::WriteOnly)) out.write(b->data);
        } else {
            m_failed.insert(key, QObject::tr("The canvas can't draw “%1”: %2").arg(name, QString::fromLocal8Bit(p->readAllStandardOutput() + p->readAllStandardError()).trimmed()));
        }
        p->deleteLater();
        emit assetsChanged();
    });
    connect(p, &QProcess::errorOccurred, this, [=](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return;       // the others end in `finished`
        m_pending.remove(key);
        m_failed.insert(key, QObject::tr("The canvas can't draw “%1”: the baker didn't start.").arg(name));
        p->deleteLater();
        emit assetsChanged();
    });
    p->start(baker, args);
}

bool Renderer::waitForAssets(int timeoutMs)
{
    QElapsedTimer clock;
    clock.start();
    while (!m_pending.isEmpty()) {
        const qint64 left = timeoutMs - clock.elapsed();
        if (left <= 0) return false;
        QEventLoop loop;
        QTimer::singleShot(int(qMin<qint64>(left, 50)), &loop, &QEventLoop::quit);
        connect(this, &Renderer::assetsChanged, &loop, &QEventLoop::quit);
        loop.exec();
    }
    return true;
}

void Renderer::forgetAssets()
{
    m_retired = std::move(m_baked);
    m_baked.clear();
    m_cache.clear();
    m_failed.clear();
}

Renderer::ResourceStatus Renderer::status(const QString &name) const
{
    ResourceStatus s;
    if (!m_project || !m_project->isOpen()) return s;
    for (const Resource &r : m_project->resources) {
        if (r.name.compare(name, Qt::CaseInsensitive) != 0) continue;
        const QString key = resourceKey(r);
        if (m_cache.contains(key)) s.state = ResourceStatus::Ready;
        else if (m_failed.contains(key)) { s.state = ResourceStatus::Failed; s.reason = m_failed.value(key); }
        else if (!QFileInfo::exists(Exporter::bakerPath())) {
            s.state = ResourceStatus::Failed;
            s.reason = QObject::tr("The baker isn't there, so the canvas draws a stand-in: %1").arg(Exporter::bakerPath());
        } else s.state = ResourceStatus::Baking;
        return s;
    }
    s.reason = QObject::tr("The project has no resource called “%1”, so the canvas draws a stand-in.").arg(name);
    return s;
}
