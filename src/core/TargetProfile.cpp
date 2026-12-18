#include "core/TargetProfile.h"

#include <QObject>
#include <QRegularExpression>

#include "core/Project.h"
#include "core/RuntimeNeeds.h"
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

QList<Violation> violations(const Project &project)
{
    QList<Violation> out;
    const TargetProfile &profile = project.target;
    if (profile.isFull() && !project.noFloat) return out;
    const QSet<QString> off = effectiveOff(profile, project.noFloat);
    QStringList keys = project.screens;
    keys << project.templates;
    for (const QString &key : std::as_const(keys)) {
        const RuntimeNeeds n = RuntimeNeedsOf::scan(project, {}, key);
        for (const QString &t : n.tags)
            if (off.contains(tagKey(t)))
                out.append({ key, t, QObject::tr("%1 uses <%2>. %3").arg(key, t, whyTagOff(profile, t)) });
        for (const QString &f : n.features)
            if (off.contains(f)) out.append({ key, f, QObject::tr("%1 needs %2. %3").arg(key, f, whySwitchOff(profile, f, project.noFloat)) });
        if (n.usesFloat && off.contains(kFloat)) out.append({ key, kFloat, QObject::tr("%1 uses float. %2").arg(key, whySwitchOff(profile, kFloat, project.noFloat)) });
    }
    return out;
}

}  // namespace Targets
