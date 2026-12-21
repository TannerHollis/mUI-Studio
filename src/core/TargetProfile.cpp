// SPDX-License-Identifier: GPL-3.0-only
#include "core/TargetProfile.h"

#include <QObject>
#include <QRegularExpression>

#include "core/Project.h"
#include "core/RuntimeNeeds.h"
#include "core/Document.h"
#include "core/XmlIO.h"

#include <functional>
#include "mui/mui_bundle.h"
#include "mui/mui_rt_target.h"

namespace Targets {

namespace {

const QString kFloat = QStringLiteral("MUI_USE_FLOAT");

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

QStringList needsOf(const QString &requires) { return requires.split(QLatin1Char(' '), Qt::SkipEmptyParts); }

bool anyOff(const QSet<QString> &off, const QString &requires)
{
    for (const QString &r : needsOf(requires))
        if (off.contains(r)) return true;
    return false;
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
    QList<Preset> out;
    unsigned count = 0;
    const mui_rt_target_preset_t *p = mui_rt_target_presets(&count);
    for (unsigned i = 0; i < count; ++i)
        out.append({ QString::fromLatin1(p[i].name).toLower(), QObject::tr(p[i].name), QObject::tr(p[i].about), p[i].engine != 0, p[i].flash, p[i].ram });
    return out;
}

TargetProfile preset(const QString &name)
{
    TargetProfile p;
    unsigned count = 0;
    const mui_rt_target_preset_t *table = mui_rt_target_presets(&count);
    for (unsigned i = 0; i < count; ++i) {
        if (QString::fromLatin1(table[i].name).toLower() != name) continue;
        p.preset = name;
        const QStringList macros = QString::fromLatin1(table[i].off).split(QLatin1Char(' '), Qt::SkipEmptyParts);
        for (const QString &m : macros) {
            bool isTag = false;
            for (const Row &t : tagRows())
                if (t.macro == m) { p.offTags.insert(t.name); isTag = true; }
            if (!isTag) p.offSwitches.insert(m);
        }
        return p;
    }
    p.preset = QStringLiteral("full");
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
        else if (it.key().startsWith(QLatin1String("MUI_USE_")))
            out.unknown << it.key();
    }
    out.unknown.sort();
    return out;
}

QList<LimitRow> limitRows()
{
    // The limits that Studio reads in a screen, by key.
    static const QSet<QString> enforced = { "MUI_MAX_TABS", "MUI_MAX_GRID", "MUI_MAX_DEPTH", "MUI_MAX_SCRIPT_ID", "MUI_MAX_CHART_SERIES" };
    QList<LimitRow> out;
    unsigned count = 0;
    const mui_rt_target_limit_t *l = mui_rt_target_limits(&count);
    for (unsigned i = 0; i < count; ++i) {
        if (QLatin1String(l[i].group) == QLatin1String("compiler")) continue;      // the compiler's own, fixed
        const QString key = *l[i].macro ? QString::fromLatin1(l[i].macro) : QString::fromLatin1(l[i].name);
        out.append({ key, QString::fromLatin1(l[i].group), QString::fromLatin1(l[i].name), QString::fromLatin1(l[i].over), int(l[i].value), l[i].check, enforced.contains(key), int(l[i].cost), int(l[i].each) });
    }
    return out;
}

int limitRamSaved(const TargetProfile &profile)
{
    int saved = 0;
    for (const LimitRow &row : limitRows()) {
        const int set = profile.limits.value(row.key);
        if (set > 0 && row.each > 0 && row.defaultValue > set) saved += (row.defaultValue - set) * row.each;
    }
    return saved;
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
            if (!tags.contains(r.name) && (anyOff(off, r.requires) || (!r.macro.isEmpty() && off.contains(r.macro)))) {
                tags.insert(r.name);
                grew = true;
            }
        }
        for (const Row &s : switches)
            if (anyOff(off, s.requires) && !off.contains(s.name)) { off.insert(s.name); grew = true; }
    }
    tags.remove(QStringLiteral("mui"));
    for (const QString &t : std::as_const(tags)) off.insert(tagKey(t));
    return off;
}

QList<MemFeature> memFeatures()
{
    return {
        { "screen", QObject::tr("Screen"), "UI_MEM_SCREEN", QObject::tr("The widgets and their texts") },
        { "images", QObject::tr("Image rows"), "UI_MEM_IMAGES", QObject::tr("The rows that a compressed or scaled image takes while it draws") },
        { "bands", QObject::tr("Display lines"), "UI_MEM_BANDS", QObject::tr("The lines being drawn, twice with double buffering") },
        { "storage", QObject::tr("Storage buffer"), "UI_MEM_STORAGE", QObject::tr("What is read ahead from external storage") },
        { "script", QObject::tr("Script memory"), "UI_MEM_SCRIPT", QObject::tr("The variables and working memory of a bundle's scripts") },
    };
}

int memSizeSet(const TargetProfile &profile, const QString &feature) { return profile.memSize.value(feature); }

QByteArray confHeader(const TargetProfile &profile, bool noFloat, const mui_bundle_uses_t &uses)
{
    char *made = mui_bundle_conf(&uses);
    if (!made) return {};
    QByteArray text(made);
    free(made);
    const qsizetype unsure = text.indexOf("/* What the tool can't tell");
    const QByteArray used = text.left(unsure < 0 ? text.size() : unsure);
    QByteArray own;
    for (auto it = profile.limits.cbegin(); it != profile.limits.cend(); ++it)
        if (it.key().startsWith(QLatin1String("MUI_MAX_")) && it.value() > 0)
            own += "#define " + it.key().toLatin1() + " " + QByteArray::number(it.value()) + "\n";
    QStringList off;
    const QSet<QString> offSet = effectiveOff(profile, noFloat);
    for (const Row &r : tagRows())
        if (offSet.contains(tagKey(r.name)) && !r.macro.isEmpty() && !off.contains(r.macro)) off << r.macro;
    for (const QString &s : offSet)
        if (!s.startsWith(QLatin1Char('<')) && !off.contains(s)) off << s;
    off.sort();
    // What the files use stays in: the build already refuses a screen that the target can't show.
    for (const QString &m : std::as_const(off))
        if (!used.contains("#define " + m.toLatin1() + " 1\n")) own += "#define " + m.toLatin1() + " 0\n";
    if (!own.isEmpty()) {
        const qsizetype at = text.indexOf("#ifndef MUI_USE_ALL");
        text.insert(at < 0 ? text.size() : at, "/* The limits of the project, and what its target turns off */\n" + own + "\n");
    }
    return text;
}

CompilerProfile::CompilerProfile(const TargetProfile &profile, bool noFloat)
{
    QStringList macros;
    const QSet<QString> offSet = effectiveOff(profile, noFloat);
    for (const Row &r : tagRows())
        if (offSet.contains(tagKey(r.name)) && !r.macro.isEmpty() && !macros.contains(r.macro)) macros << r.macro;
    for (const QString &s : offSet)
        if (!s.startsWith(QLatin1Char('<')) && !macros.contains(s)) macros << s;
    macros.sort();
    off = macros.join(QLatin1Char(' ')).toLatin1();
    QList<QByteArray> names;
    QList<mui_bundle_limit_t> limits;
    for (auto it = profile.limits.cbegin(); it != profile.limits.cend(); ++it)
        if (it.key().startsWith(QLatin1String("MUI_")) && it.value() > 0) names << it.key().toLatin1();
    for (const QByteArray &n : std::as_const(names)) limits.append({ n.constData(), profile.limits.value(QString::fromLatin1(n)) });
    char err[96] = {};
    if (off.isEmpty() && limits.isEmpty()) { mui_bundle_set_profile(nullptr, err); return; }
    const mui_bundle_profile_t p{ off.constData(), limits.isEmpty() ? nullptr : limits.constData(), size_t(limits.size()) };
    if (!mui_bundle_set_profile(&p, err)) error = QString::fromUtf8(err);
}

CompilerProfile::~CompilerProfile()
{
    char err[96];
    mui_bundle_set_profile(nullptr, err);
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
        if (t.name == tag)
            for (const QString &need : needsOf(t.requires))
                if (!switchAllowed(profile, need)) return QObject::tr("%1 needs %2, which the target has off.").arg(tag, need);
    return QObject::tr("The target of this project has no %1.").arg(tag);
}

QString whySwitchOff(const TargetProfile &profile, const QString &macro, bool noFloat)
{
    if (switchAllowed(profile, macro, noFloat)) return {};
    if (profile.offSwitches.contains(macro) || (noFloat && macro == kFloat)) return QObject::tr("The target of this project has %1 off.").arg(macro);
    for (const Row &s : switchRows())
        if (s.name == macro)
            for (const QString &need : needsOf(s.requires))
                if (!switchAllowed(profile, need, noFloat)) return QObject::tr("%1 is off, which %2 needs.").arg(need, macro);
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
        if (t.name == tag)
            for (const QString &need : needsOf(t.requires)) p = withSwitch(p, need, true);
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
        if (s.name == macro)
            for (const QString &need : needsOf(s.requires)) p = withSwitch(p, need, true);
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
        // What Studio reads in a screen: the number of elements, and the limits of the runtime that a screen can break.
        const int maxElements = profile.limits.value(QStringLiteral("elements"));
        const auto lim = [&](const char *k) { return profile.limits.value(QLatin1String(k)); };
        if (maxElements > 0 || lim("MUI_MAX_TABS") || lim("MUI_MAX_GRID") || lim("MUI_MAX_DEPTH") || lim("MUI_MAX_SCRIPT_ID") || lim("MUI_MAX_CHART_SERIES")) {
            const XmlResult xml = XmlIO::parse(project.screenXml(key));
            int count = 0;
            const auto over = [&](const QString &what, int has, int allowed) {
                out.append({ key, what, QObject::tr("%1: %2 is %3, and the target allows %4.").arg(key, what).arg(has).arg(allowed) });
            };
            std::function<void(const Node *, int)> walk = [&](const Node *node, int depth) {
                const bool real = node->isElement() && node->tag != QLatin1String("style") && node->tag != QLatin1String("script") && node->tag != QLatin1String("mui");
                if (real) ++count;
                if (real && lim("MUI_MAX_DEPTH") && depth + 1 > lim("MUI_MAX_DEPTH")) over(QObject::tr("The nesting of <%1>").arg(node->tag), depth + 1, lim("MUI_MAX_DEPTH"));
                if (real && lim("MUI_MAX_SCRIPT_ID") && node->attr("id").toUtf8().size() + 1 > lim("MUI_MAX_SCRIPT_ID"))
                    over(QObject::tr("The bytes of the id “%1”, with the final zero").arg(node->attr("id")), int(node->attr("id").toUtf8().size()) + 1, lim("MUI_MAX_SCRIPT_ID"));
                if (node->tag == QLatin1String("tabview") && lim("MUI_MAX_TABS")) {
                    int tabs = 0;
                    for (const Node *c : node->children) tabs += c->tag == QLatin1String("tab");
                    if (tabs > lim("MUI_MAX_TABS")) over(QObject::tr("The tabs of a tab view"), tabs, lim("MUI_MAX_TABS"));
                }
                if (node->tag == QLatin1String("grid") && lim("MUI_MAX_GRID"))
                    for (const char *attr : { "rows", "cols" }) {
                        const int tracks = node->has(QLatin1String(attr)) ? int(node->attr(QLatin1String(attr)).count(QLatin1Char(','))) + 1 : 0;
                        if (tracks > lim("MUI_MAX_GRID")) over(QObject::tr("The %1 of a grid").arg(QLatin1String(attr) == QLatin1String("rows") ? QObject::tr("rows") : QObject::tr("columns")), tracks, lim("MUI_MAX_GRID"));
                    }
                if (node->tag == QLatin1String("chart") && lim("MUI_MAX_CHART_SERIES")) {
                    const int series = int(node->attr("values").count(QLatin1Char('|'))) + 1;
                    if (node->has("values") && series > lim("MUI_MAX_CHART_SERIES")) over(QObject::tr("The series of a chart"), series, lim("MUI_MAX_CHART_SERIES"));
                }
                for (const Node *c : node->children) walk(c, real ? depth + 1 : depth);
            };
            if (xml.ok()) walk(xml.root.get(), 0);
            if (maxElements > 0 && count > maxElements)
                out.append({ key, QStringLiteral("elements"), QObject::tr("%1 has %2 elements, and the target allows %3 on a screen.").arg(key).arg(count).arg(maxElements) });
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
        { "bg", "MUI_USE_STYLES" }, { "color", "MUI_USE_STYLES" }, { "radius", "MUI_USE_STYLES" },
        { "border", "MUI_USE_STYLES" }, { "border-color", "MUI_USE_STYLES" }, { "theme", "MUI_USE_STYLES" },
        { "shadow", "MUI_USE_SHADOW" }, { "opacity", "MUI_USE_OPACITY" }, { "touch", "MUI_USE_TOUCH_EXTRAS" },
        { "goto", "MUI_USE_PAGES" }, { "back", "MUI_USE_PAGES" },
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
