#include "core/TargetProfile.h"

#include <QObject>
#include <QRegularExpression>

#include "core/Project.h"
#include "core/RuntimeNeeds.h"
#include "core/Document.h"
#include "core/XmlIO.h"

#include <functional>
#include "mui/mui_rt_target.h"

namespace Targets {

namespace {

const QString kFloat = QStringLiteral("MUI_SC_FLOAT");

struct Row {
    QString name, macro, requires;
    int flash = 0;
};

QList<Row> tagRows()
{
    QList<Row> out;
    unsigned count = 0;
    const mui_rt_target_tag_t *t = mui_rt_target_tags(&count);
    for (unsigned i = 0; i < count; ++i) out.append({ QString::fromLatin1(t[i].name), QString::fromLatin1(t[i].macro), QString::fromLatin1(t[i].requires), t[i].flash });
    return out;
}

QList<Row> switchRows()
{
    QList<Row> out;
    unsigned count = 0;
    const mui_rt_target_switch_t *s = mui_rt_target_switches(&count);
    for (unsigned i = 0; i < count; ++i) out.append({ QString::fromLatin1(s[i].macro), QString(), QString::fromLatin1(s[i].requires), s[i].flash });
    return out;
}

QString tagKey(const QString &tag) { return QStringLiteral("<%1>").arg(tag); }

// The tags of a profile with the pairs that go together: a tab needs a tabview, and a tabview needs a tab.
QSet<QString> offTagsOf(const TargetProfile &profile)
{
    QSet<QString> t = profile.offTags;
    if (t.contains(QStringLiteral("tab")) || t.contains(QStringLiteral("tabview"))) t << QStringLiteral("tab") << QStringLiteral("tabview");
    return t;
}

}  // namespace

QList<Preset> presets()
{
    return {
        { QStringLiteral("minimal"), QObject::tr("Minimal"), QObject::tr("Panels, labels, buttons, and rows and columns. No animation, shadows, images that scale, or float.") },
        { QStringLiteral("standard"), QObject::tr("Standard"), QObject::tr("The common widgets, timers, and navigation. No charts, arcs, rollers, shadows, or float.") },
        { QStringLiteral("full"), QObject::tr("Full"), QObject::tr("Everything that the runtime has.") },
    };
}

TargetProfile preset(const QString &name)
{
    TargetProfile p;
    p.preset = name;
    const auto offT = [&](std::initializer_list<const char *> l) { for (const char *t : l) p.offTags.insert(QLatin1String(t)); };
    const auto offS = [&](std::initializer_list<const char *> l) { for (const char *s : l) p.offSwitches.insert(QLatin1String(s)); };
    if (name == QLatin1String("minimal")) {
        offT({ "image", "separator", "progress", "slider", "toggle", "checkbox", "radio", "textfield", "listbox", "combobox", "scrollbar",
               "tooltip", "grid", "textarea", "arc", "spinner", "roller", "chart", "dialog", "tabview", "tab", "keyboard", "scrollview" });
        offS({ "MUI_CFG_ANIM", "MUI_CFG_STATE_ANIM", "MUI_CFG_EASING_EXTRA", "MUI_CFG_SHADOW", "MUI_CFG_OPACITY", "MUI_CFG_TOUCH_THROUGH",
               "MUI_CFG_IMG_NINE", "MUI_CFG_IMG_SCALE", "MUI_CFG_IMG_RLE", "MUI_CFG_KINETIC", "MUI_CFG_FLEX_WRAP", "MUI_RT_WATCH",
               "MUI_RT_TIMERS", "MUI_RT_THEME", "MUI_SC_FLOAT", "MUI_SC_ASSETS", "MUI_SC_ARRAYS", "MUI_SC_STRINGS", "MUI_SC_TEMPLATES",
               "MUI_SC_ATTACH", "MUI_SC_LISTS" });
    } else if (name == QLatin1String("standard")) {
        offT({ "textarea", "arc", "spinner", "roller", "chart", "keyboard", "tooltip", "scrollbar" });
        offS({ "MUI_CFG_SHADOW", "MUI_CFG_EASING_EXTRA", "MUI_CFG_IMG_NINE", "MUI_CFG_KINETIC", "MUI_SC_FLOAT" });
    } else {
        p.preset = QStringLiteral("full");
    }
    return p;
}

Imported fromFirmware(const QString &text)
{
    Imported out;
    static const QRegularExpression define(QStringLiteral(R"((?:^|\s|#\s*define\s+|-D)(MUI_[A-Z0-9_]+)\s*(?:=|\s)\s*(-?\w+))"), QRegularExpression::MultilineOption);
    QHash<QString, QString> values;
    for (const QString &line : text.split(QLatin1Char('\n'))) {
        QString s = line;
        if (s.trimmed().startsWith(QLatin1String("//"))) continue;
        s.remove(QRegularExpression(QStringLiteral(R"(/\*.*?\*/)")));
        for (QRegularExpressionMatchIterator it = define.globalMatch(s); it.hasNext();) {      // options can share a line
            const QRegularExpressionMatch m = it.next();
            values.insert(m.captured(1), m.captured(2));
        }
    }
    const auto isOff = [&](const QString &name) { return values.contains(name) && values.value(name) == QLatin1String("0"); };
    QSet<QString> known;
    for (const Row &t : tagRows()) {
        if (t.macro.isEmpty()) continue;
        known << t.macro;
        if (isOff(t.macro)) out.profile.offTags.insert(t.name);
    }
    for (const Row &s : switchRows()) {
        known << s.name;
        if (!isOff(s.name)) continue;
        if (s.name == kFloat) out.noFloat = true;
        else out.profile.offSwitches.insert(s.name);
    }
    for (auto it = values.begin(); it != values.end(); ++it) {
        if (known.contains(it.key())) ++out.found;
        else if (it.key().startsWith(QLatin1String("MUI_USE_")) || it.key().startsWith(QLatin1String("MUI_CFG_")) || it.key().startsWith(QLatin1String("MUI_RT_")) || it.key().startsWith(QLatin1String("MUI_SC_")))
            out.unknown << it.key();
    }
    out.unknown.sort();
    return out;
}

QList<Item> items()
{
    QList<Item> out;
    unsigned count = 0;
    const mui_rt_target_tag_t *tags = mui_rt_target_tags(&count);
    for (unsigned i = 0; i < count; ++i)
        if (QLatin1String(tags[i].name) != QLatin1String("mui") && tags[i].flash)
            out.append({ QString::fromLatin1(tags[i].name), true, QObject::tr("Widgets"), QString(), int(tags[i].flash) });
    const mui_rt_target_switch_t *sw = mui_rt_target_switches(&count);
    for (unsigned i = 0; i < count; ++i) {
        if (sw[i].engine) continue;         // the muis engine cannot be left out of a build that has scripts
        const QString group = QLatin1String(sw[i].group) == QLatin1String("display") ? QObject::tr("Drawing")
                              : QLatin1String(sw[i].group) == QLatin1String("script") ? QObject::tr("Scripts") : QObject::tr("Runtime");
        QString about = QString::fromLatin1(sw[i].enables);
        about.remove(QLatin1Char('`'));
        out.append({ QString::fromLatin1(sw[i].macro), false, group, about, int(sw[i].flash) });
    }
    return out;
}

QSet<QString> effectiveOff(const TargetProfile &profile, bool noFloat)
{
    QSet<QString> off = profile.offSwitches;
    if (noFloat) off.insert(kFloat);
    QSet<QString> tags = offTagsOf(profile);
    const QList<Row> switches = switchRows(), rows = tagRows();
    // Until nothing more turns off: a widget's switch is off when all its tags are, and what needs an off switch is off.
    for (bool grew = true; grew;) {
        grew = false;
        for (const Row &r : rows) {
            if (!r.macro.isEmpty() && !off.contains(r.macro)) {
                bool all = true;
                for (const Row &o : rows) if (o.macro == r.macro && !tags.contains(o.name)) all = false;
                if (all) { off.insert(r.macro); grew = true; }
            }
            if (!tags.contains(r.name) && ((!r.requires.isEmpty() && off.contains(r.requires)) || (!r.macro.isEmpty() && off.contains(r.macro)))) {
                tags.insert(r.name);
                grew = true;
            }
        }
        for (const Row &s : switches)
            if (!s.requires.isEmpty() && off.contains(s.requires) && !off.contains(s.name)) { off.insert(s.name); grew = true; }
    }
    tags.remove(QStringLiteral("mui"));
    for (const QString &t : std::as_const(tags)) off.insert(tagKey(t));
    return off;
}

bool tagAllowed(const TargetProfile &profile, const QString &tag)
{
    if (tag == QLatin1String("mui")) return true;
    return !effectiveOff(profile, false).contains(tagKey(tag));
}

bool switchAllowed(const TargetProfile &profile, const QString &macro, bool noFloat)
{
    return !effectiveOff(profile, noFloat).contains(macro);
}

QString whyTagOff(const TargetProfile &profile, const QString &tag)
{
    if (tagAllowed(profile, tag)) return {};
    if (offTagsOf(profile).contains(tag)) return QObject::tr("The target of this project has no %1.").arg(tag);
    for (const Row &t : tagRows())
        if (t.name == tag && !t.requires.isEmpty()) return QObject::tr("%1 needs %2, which the target has off.").arg(tag, t.requires);
    return QObject::tr("The target of this project has no %1.").arg(tag);
}

QString whySwitchOff(const TargetProfile &profile, const QString &macro, bool noFloat)
{
    if (switchAllowed(profile, macro, noFloat)) return {};
    if (profile.offSwitches.contains(macro) || (noFloat && macro == kFloat)) return QObject::tr("The target of this project has %1 off.").arg(macro);
    for (const Row &s : switchRows())
        if (s.name == macro && !s.requires.isEmpty()) return QObject::tr("%1 is off, which %2 needs.").arg(s.requires, macro);
    return QObject::tr("The target of this project has %1 off.").arg(macro);
}

int savedFlash(const TargetProfile &profile, bool noFloat)
{
    const QSet<QString> off = effectiveOff(profile, noFloat);
    int sum = 0;
    for (const Row &s : switchRows())
        if (off.contains(s.name)) sum += s.flash;
    for (const Row &t : tagRows())
        if (off.contains(tagKey(t.name))) sum += t.flash;
    return sum;
}

TargetProfile withTag(const TargetProfile &profile, const QString &tag, bool on)
{
    TargetProfile p = profile;
    p.preset.clear();
    if (!on) {
        p.offTags.insert(tag);
        return p;
    }
    p.offTags.remove(tag);
    if (tag == QLatin1String("tab")) p.offTags.remove(QStringLiteral("tabview"));
    if (tag == QLatin1String("tabview")) p.offTags.remove(QStringLiteral("tab"));
    for (const Row &t : tagRows())
        if (t.name == tag && !t.requires.isEmpty()) p = withSwitch(p, t.requires, true);
    return p;
}

TargetProfile withSwitch(const TargetProfile &profile, const QString &macro, bool on)
{
    TargetProfile p = profile;
    p.preset.clear();
    if (!on) {
        p.offSwitches.insert(macro);
        return p;
    }
    p.offSwitches.remove(macro);
    for (const Row &t : tagRows())          // a widget's switch comes on with one of its tags
        if (t.macro == macro) { p.offTags.remove(t.name); break; }
    for (const Row &s : switchRows())
        if (s.name == macro && !s.requires.isEmpty()) p = withSwitch(p, s.requires, true);
    p.preset.clear();
    return p;
}

QList<Violation> violations(const Project &project) { return violations(project, project.target, project.noFloat); }

QList<Violation> violations(const Project &project, const TargetProfile &profile, bool noFloat)
{
    QList<Violation> out;
    if (profile.isFull() && !noFloat) return out;
    if (const int lim = profile.limits.value(QStringLiteral("screens")); lim > 0 && project.screens.size() > lim)
        out.append({ QString(), QStringLiteral("screens"), QObject::tr("The project has %1 screens, and the target allows %2.").arg(project.screens.size()).arg(lim) });
    const QSet<QString> off = effectiveOff(profile, noFloat);
    QStringList keys = project.screens;
    keys << project.templates;
    for (const QString &key : std::as_const(keys)) {
        if (const int lim = profile.limits.value(QStringLiteral("elements")); lim > 0) {
            const XmlResult xml = XmlIO::parse(project.screenXml(key));
            int count = 0;
            std::function<void(const Node *)> walk = [&](const Node *node) {
                if (node->isElement() && node->tag != QLatin1String("style") && node->tag != QLatin1String("script") && node->tag != QLatin1String("mui")) ++count;
                for (const Node *c : node->children) walk(c);
            };
            if (xml.ok()) walk(xml.root.get());
            if (count > lim) out.append({ key, QStringLiteral("elements"), QObject::tr("%1 has %2 elements, and the target allows %3 on a screen.").arg(key).arg(count).arg(lim) });
        }
        const RuntimeNeeds n = RuntimeNeedsOf::scan(project, {}, key);
        for (const QString &t : n.tags)
            if (off.contains(tagKey(t)))
                out.append({ key, t, QObject::tr("%1 uses <%2>. %3").arg(key, t, whyTagOff(profile, t)) });
        for (const QString &f : n.features)
            if (off.contains(f)) out.append({ key, f, QObject::tr("%1 needs %2. %3").arg(key, f, whySwitchOff(profile, f, noFloat)) });
        if (n.usesFloat && off.contains(kFloat)) out.append({ key, kFloat, QObject::tr("%1 uses float. %2").arg(key, whySwitchOff(profile, kFloat, noFloat)) });
    }
    return out;
}

quint16 scriptWithout(const TargetProfile &profile, bool noFloat)
{
    const QSet<QString> off = effectiveOff(profile, noFloat);
    quint16 mask = 0;
    unsigned count = 0;
    const mui_rt_target_switch_t *s = mui_rt_target_switches(&count);
    for (unsigned i = 0; i < count; ++i)
        if (s[i].script && off.contains(QString::fromLatin1(s[i].macro))) mask |= s[i].script;
    return mask;
}

QString switchOfAttribute(const QString &a)
{
    static const QHash<QString, QString> map = {
        { "bg", "MUI_RT_STYLE_ATTRS" }, { "color", "MUI_RT_STYLE_ATTRS" }, { "radius", "MUI_RT_STYLE_ATTRS" },
        { "border", "MUI_CFG_BORDER" }, { "border-color", "MUI_CFG_BORDER" }, { "shadow", "MUI_CFG_SHADOW" },
        { "opacity", "MUI_CFG_OPACITY" }, { "touch", "MUI_CFG_TOUCH_THROUGH" }, { "theme", "MUI_RT_THEME" },
        { "goto", "MUI_RT_PAGES" }, { "back", "MUI_RT_PAGES" }, { "id", "MUI_RT_IDS" },
        { "onclick", "MUI_RT_HANDLERS" }, { "onchange", "MUI_RT_HANDLERS" }, { "onsubmit", "MUI_RT_HANDLERS" }, { "onchoice", "MUI_RT_HANDLERS" },
        { "grow", "MUI_USE_FLEX" }, { "margin", "MUI_USE_FLEX" }, { "self", "MUI_USE_FLEX" },
        { "row", "MUI_USE_GRID" }, { "col", "MUI_USE_GRID" }, { "row-span", "MUI_USE_GRID" }, { "col-span", "MUI_USE_GRID" }, { "cell", "MUI_USE_GRID" },
    };
    return map.value(a);
}

bool attributeAllowed(const TargetProfile &profile, const QString &attribute, bool noFloat)
{
    const QString macro = switchOfAttribute(attribute);
    return macro.isEmpty() || switchAllowed(profile, macro, noFloat);
}

QStringList describe(const Project &project)
{
    const TargetProfile &p = project.target;
    if (p.isFull() && !project.noFloat) return {};
    QStringList out;
    QStringList off = QStringList(p.offTags.begin(), p.offTags.end()) + QStringList(p.offSwitches.begin(), p.offSwitches.end());
    off.sort();
    out << QObject::tr("The target of this project%1 leaves out: %2").arg(p.preset.isEmpty() ? QString() : QObject::tr(" (%1)").arg(p.preset), off.isEmpty() ? QObject::tr("nothing but float") : off.join(QStringLiteral(", ")));
    out << QObject::tr("  That saves about %1 bytes of flash, which is an estimate: items that share code save a bit less.").arg(savedFlash(p, project.noFloat));
    const QList<Violation> v = violations(project);
    out << (v.isEmpty() ? QObject::tr("  The screens and scripts are inside it.") : QObject::tr("  %1 places are outside it.").arg(v.size()));
    return out;
}

}  // namespace Targets
