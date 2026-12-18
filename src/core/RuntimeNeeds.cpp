#include "RuntimeNeeds.h"

#include "Document.h"
#include "Project.h"
#include "XmlIO.h"

#include <QRegularExpression>
#include <QSet>
#include <functional>

namespace {
// The tags that the library provides, in the order of mui_rt.h.
const QStringList kTags{ "mui", "panel", "label", "button", "checkbox", "toggle", "slider", "progress", "separator",
                         "textfield", "image", "row", "column", "grid", "tabview", "tab", "keyboard", "dialog",
                         "scrollview", "listbox", "radio", "combobox", "textarea", "roller", "arc", "spinner",
                         "scrollbar", "tooltip", "chart" };
const QSet<QString> kStyleAttrs{ "bg", "color", "radius", "border", "border-color", "shadow" };
}  // namespace

QStringList RuntimeNeeds::describe() const
{
    QStringList out;
    out << QObject::tr("The firmware needs these tags: %1").arg(tags.join(QStringLiteral(", ")));
    out << QObject::tr("  Register them with mui_rt_register(): %1")
               .arg(QStringList(tags).replaceInStrings(QRegularExpression("^"), "&mui_rt_tag_").join(QStringLiteral(", ")));
    if (!features.isEmpty())
        out << QObject::tr("  Leave these switches on: %1").arg(features.join(QStringLiteral(", ")));
    out << (usesFloat ? QObject::tr("  A script uses float, so the firmware needs MUI_SC_FLOAT=1.")
                      : QObject::tr("  No script uses float, so the firmware can be built with MUI_SC_FLOAT=0."));
    return out;
}

RuntimeNeeds RuntimeNeedsOf::scan(const Project &project)
{
    QSet<QString> tags{ "mui" };
    QSet<QString> features;
    RuntimeNeeds needs;
    static const QRegularExpression floats(QStringLiteral(R"(\bfloat\b|\b\d+\.\d+\b)"));
    static const QRegularExpression animate(QStringLiteral(R"(\banimate\s*\()"));
    static const QRegularExpression timers(QStringLiteral(R"(\b(after|every|timer)\s*\()"));

    QStringList keys = project.screens;
    keys << project.templates;
    for (const QString &key : std::as_const(keys)) {
        const XmlResult xml = XmlIO::parse(project.screenXml(key));
        if (!xml.ok()) continue;
        std::function<void(const Node *)> walk = [&](const Node *n) {
            if (n->tag == QLatin1String("script")) {
                features.insert("MUI_RT_SCRIPTS");
                if (n->attr("type") == QLatin1String("muis")) {
                    if (floats.match(n->text).hasMatch()) needs.usesFloat = true;
                    if (animate.match(n->text).hasMatch()) features.insert("MUI_CFG_ANIM");
                    if (timers.match(n->text).hasMatch()) features.insert("MUI_RT_TIMERS");
                }
            } else if (n->tag == QLatin1String("style")) {
                features.insert("MUI_RT_CLASSES");
            } else if (n->isElement()) {
                tags.insert(n->tag);
                for (const Attr &a : n->attrs) {
                    if (kStyleAttrs.contains(a.name)) features.insert("MUI_RT_STYLE_ATTRS");
                    if (a.name == QLatin1String("class")) features.insert("MUI_RT_CLASSES");
                    if (a.name == QLatin1String("opacity")) features.insert("MUI_CFG_OPACITY");
                }
            }
            for (const Node *c : n->children) walk(c);
        };
        walk(xml.root.get());
    }
    for (const QString &t : kTags)
        if (tags.contains(t)) needs.tags << t;
    for (const QString &t : std::as_const(tags))
        if (!kTags.contains(t)) needs.tags << t;             // a tag of the implementer's own
    needs.features = QStringList(features.begin(), features.end());
    needs.features.sort();
    return needs;
}
