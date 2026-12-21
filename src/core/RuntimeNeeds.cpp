// SPDX-License-Identifier: GPL-3.0-only
#include "RuntimeNeeds.h"

#include "Document.h"
#include "Project.h"
#include "ScriptStarter.h"
#include "XmlIO.h"

#include "mui/mui_bundle.h"
#include "mui/mui_rt_target.h"
#include "mui_sc_bc.h"

#include <QRegularExpression>
#include <QSet>
#include <cstdlib>
#include <functional>

namespace {
// The tags that the library provides, in the order of mui_rt.h.
const QStringList kTags{ "mui", "panel", "label", "button", "checkbox", "toggle", "slider", "progress", "separator",
                         "textfield", "image", "row", "column", "grid", "tabview", "tab", "keyboard", "dialog",
                         "scrollview", "listbox", "radio", "combobox", "textarea", "roller", "arc", "spinner",
                         "scrollbar", "tooltip", "chart" };
}  // namespace

QStringList RuntimeNeeds::describe() const
{
    QStringList out;
    out << QObject::tr("The firmware needs these tags: %1").arg(tags.join(QStringLiteral(", ")));
    out << QObject::tr("  Register them with mui_rt_register(): %1")
               .arg(QStringList(tags).replaceInStrings(QRegularExpression("^"), "&mui_rt_tag_").join(QStringLiteral(", ")));
    if (!features.isEmpty()) {
        QStringList items;
        for (const QString &f : features) items << (flash.value(f) ? QObject::tr("%1 (about %2 bytes)").arg(f).arg(flash.value(f)) : f);
        out << QObject::tr("  Leave these switches on: %1").arg(items.join(QStringLiteral(", ")));
        out << QObject::tr("  Each size is what leaving that one out saves alone, not a sum.");
    }
    if (!limits.isEmpty()) out << QObject::tr("  Raise these limits: %1").arg(limits.join(QStringLiteral("; ")));
    out << (usesFloat ? QObject::tr("  A script uses float, so the firmware needs MUI_SC_FLOAT=1.")
                      : QObject::tr("  No script uses float, so the firmware can be built with MUI_SC_FLOAT=0."));
    return out;
}

RuntimeNeeds RuntimeNeedsOf::scan(const Project &project, const QByteArray &scriptImage, const QString &onlyKey)
{
    QSet<QString> tags{ "mui" };
    QSet<QString> features;
    RuntimeNeeds needs;
    int items = 0, text = 0, script = 0, tabs = 0;
    const bool haveImage = scriptImage.size() > 5;
    static const QRegularExpression floats(QStringLiteral(R"(\bfloat\b|\b\d+\.\d+\b)"));
    static const QRegularExpression animate(QStringLiteral(R"(\banimate\s*\()"));
    static const QRegularExpression timers(QStringLiteral(R"(\b(after|every|cancel)\s*\()"));

    QStringList keys = project.screens;
    keys << project.templates;
    if (!onlyKey.isEmpty()) keys = QStringList{ onlyKey };
    for (const QString &key : std::as_const(keys)) {
        XmlResult xml = XmlIO::parse(project.screenXml(key));
        if (!xml.ok()) continue;
        // A script of comments only, such as the one that Studio starts with, needs nothing.
        for (qsizetype i = xml.root->children.size() - 1; i >= 0; --i) {
            const Node *s = xml.root->children[i];
            if (s->tag == QLatin1String("script") && s->attr("type") == QLatin1String("muis") && !ScriptStarter::hasCode(s->text)) delete xml.root->children.takeAt(i);
        }
        std::function<void(const Node *)> walk = [&](const Node *n) {
            if (n->tag == QLatin1String("script")) {
                features.insert("MUI_RT_SCRIPTS");
                script = qMax(script, int(n->text.toUtf8().size()));
                if (n->attr("type") == QLatin1String("muis")) {
                    if (!haveImage) {       // the compiled image says it better
                        if (floats.match(n->text).hasMatch()) needs.usesFloat = true;
                        if (animate.match(n->text).hasMatch()) features.insert("MUI_CFG_ANIM");
                        if (timers.match(n->text).hasMatch()) features.insert("MUI_RT_TIMERS");
                    }
                }
            } else if (n->isElement() && n->tag != QLatin1String("style")) {
                tags.insert(n->tag);
                text = qMax(text, int(n->text.trimmed().toUtf8().size()));
                if (n->has("items")) items = qMax(items, int(n->attr("items").count(QLatin1Char('|'))) + 1);
                if (n->tag == QLatin1String("tabview")) {
                    int t = 0;
                    for (const Node *c : n->children) t += c->tag == QLatin1String("tab");
                    tabs = qMax(tabs, t);
                }
            }
            for (const Node *c : n->children) walk(c);
        };
        walk(xml.root.get());
        // What the compiled screen records in bytes 5 to 7 of its header.
        const QByteArray text = XmlIO::write(xml.root.get(), xml.device).toUtf8();
        uint8_t *screen = nullptr;
        uint32_t size = 0;
        char error[96];
        if (mui_bundle_compile_screen(text.constData(), size_t(text.size()), &screen, &size, error)) {
            if (size >= 8) {
                const uint32_t mask = screen[5] | uint32_t(screen[6]) << 8 | uint32_t(screen[7]) << 16;
                for (unsigned bit = 0; bit < MUI_RT_NEED_COUNT; ++bit)
                    if (mask >> bit & 1u) features.insert(QString::fromLatin1(mui_rt_need_name(bit)));
            }
            free(screen);
        }
    }
    if (haveImage) {                  // byte 5 of the script image
        const uint8_t bits = uint8_t(scriptImage[5]);
        static const char *const names[] = MUI_SC_NEEDS_NAMES;
        for (unsigned bit = 0; bit < 6; ++bit)
            if (bits >> bit & 1u) {
                if (bit == 0) needs.usesFloat = true;
                else features.insert(QString::fromLatin1(names[bit]));
            }
    }
    auto limit = [&](const char *macro, int value, int normal) {
        if (value > normal) needs.limits << QStringLiteral("%1 at least %2 (the default is %3)").arg(QLatin1String(macro)).arg(value).arg(normal);
    };
    limit("MUI_RT_ITEMS_MAX", items, 32);
    limit("MUI_CFG_TABS_MAX", tabs, 6);
    // The image formats of the resources.
    for (const Resource &r : project.resources) {
        if (r.kind != Resource::Kind::Image) continue;
        if (r.imageType == QLatin1String("argb")) features.insert("MUI_CFG_IMG_ARGB");
        if (r.imageType.startsWith(QLatin1Char('p'))) features.insert("MUI_CFG_IMG_PALETTE");
        if (r.imageType == QLatin1String("native-alpha")) features.insert("MUI_CFG_IMG_ALPHA");
        if (r.rle) features.insert("MUI_CFG_IMG_RLE");
    }
    // The tags and what they need, then what the switches need, then the muis engine.
    unsigned count = 0;
    const mui_rt_target_tag_t *tagTable = mui_rt_target_tags(&count);
    for (unsigned i = 0; i < count; ++i) {
        const QString name = QString::fromLatin1(tagTable[i].name);
        if (!tags.contains(name)) continue;

        if (*tagTable[i].macro) { features.insert(QString::fromLatin1(tagTable[i].macro)); needs.flash.insert(QString::fromLatin1(tagTable[i].macro), tagTable[i].flash); }
        if (*tagTable[i].requires) features.insert(QString::fromLatin1(tagTable[i].requires));
    }
    const mui_rt_target_switch_t *switches = mui_rt_target_switches(&count);
    if (features.contains("MUI_RT_SCRIPTS") || haveImage)
        for (unsigned i = 0; i < count; ++i)
            if (switches[i].engine) features.insert(QString::fromLatin1(switches[i].macro));
    for (bool grew = true; grew;) {                   // a switch brings the ones that it needs
        grew = false;
        for (unsigned i = 0; i < count; ++i)
            if (features.contains(QString::fromLatin1(switches[i].macro)) && *switches[i].requires &&
                !features.contains(QString::fromLatin1(switches[i].requires))) {
                features.insert(QString::fromLatin1(switches[i].requires));
                grew = true;
            }
    }
    for (unsigned i = 0; i < count; ++i)
        if (features.contains(QString::fromLatin1(switches[i].macro))) needs.flash.insert(QString::fromLatin1(switches[i].macro), switches[i].flash);
    if (tags.remove("mgui")) tags.insert("mui");                      // the old name of the root
    if (tags.contains("tab") || tags.contains("tabview")) tags << "tab" << "tabview";   // each needs the other
    for (const QString &t : kTags)
        if (tags.contains(t)) needs.tags << t;
    for (const QString &t : std::as_const(tags))
        if (!kTags.contains(t)) needs.tags << t;             // a tag of the implementer's own
    needs.features = QStringList(features.begin(), features.end());
    needs.features.sort();
    return needs;
}
