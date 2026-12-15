#include "core/Schema.h"

#include <QHash>

namespace {

PropDef P(QString name, QString label, PropType type, QString category, QString fallback = {},
          QString help = {})
{
    PropDef p;
    p.name = std::move(name);
    p.label = std::move(label);
    p.type = type;
    p.category = std::move(category);
    p.fallback = std::move(fallback);
    p.help = std::move(help);
    return p;
}

PropDef Choice(QString name, QString label, QString category, QStringList choices, QString fallback,
               QString help = {})
{
    PropDef p = P(std::move(name), std::move(label), PropType::Choice, std::move(category), std::move(fallback), std::move(help));
    p.choices = std::move(choices);
    return p;
}

PropDef Int(QString name, QString label, QString category, int fallback, int min, int max, QString help = {})
{
    PropDef p = P(std::move(name), std::move(label), PropType::Integer, std::move(category), QString::number(fallback), std::move(help));
    p.min = min;
    p.max = max;
    return p;
}

QList<PropDef> commonProps()
{
    const QString design = QStringLiteral("Design"), layout = QStringLiteral("Layout"),
                  look = QStringLiteral("Appearance"), behavior = QStringLiteral("Behavior"),
                  events = QStringLiteral("Events");
    return {
        P("id", "Name", PropType::Text, design, {}, "A name for scripts and for exported code."),
        P("x", "Left", PropType::Dimension, layout, "0", "Distance from the left of the parent. A number or a percentage."),
        P("y", "Top", PropType::Dimension, layout, "0", "Distance from the top of the parent. A number or a percentage."),
        P("w", "Width", PropType::Dimension, layout, {}, "A number or a percentage. Empty sizes the element to fit."),
        P("h", "Height", PropType::Dimension, layout, {}, "A number or a percentage. Empty sizes the element to fit."),
        P("bg", "Background", PropType::Color, look, {}, "The fill color. Empty uses the style."),
        P("color", "Text color", PropType::Color, look, {}, "Empty uses the style."),
        Int("radius", "Corner radius", look, 0, 0, 255),
        Int("border", "Border width", look, 0, 0, 32),
        P("border-color", "Border color", PropType::Color, look),
        Int("shadow", "Shadow blur", look, 0, 0, 32),
        P("opacity", "Opacity", PropType::Opacity, look, "255", "0 is invisible and 255 is solid."),
        P("font", "Font", PropType::Font, look),
        P("hidden", "Hidden", PropType::Boolean, behavior, "false"),
        P("disabled", "Disabled", PropType::Boolean, behavior, "false"),
        P("onclick", "On click", PropType::Handler, events),
        P("onchange", "On change", PropType::Handler, events),
        P("onsubmit", "On submit", PropType::Handler, events),
    };
}

QList<TagDef> makeTags()
{
    const QString data = QStringLiteral("Data");
    QList<TagDef> t;

    TagDef panel{ "panel", "Panel", "Containers", "A rectangle that holds other elements.", QSize(120, 80), true };
    t << panel;

    TagDef label{ "label", "Label", "Common", "Text that the user reads.", QSize(), false, true, "Label" };
    label.props = {
        Choice("align", "Alignment", "Appearance", { "left", "center", "right" }, "left"),
        Choice("wrap", "Wrapping", "Appearance", { "none", "ellipsis", "words" }, "none"),
    };
    t << label;

    TagDef button{ "button", "Button", "Common", "A control that the user presses.", QSize(), false, true, "Button" };
    t << button;

    TagDef checkbox{ "checkbox", "Check box", "Common", "A box that is on or off.", QSize(), false, false };
    checkbox.props = { P("text", "Text", PropType::Text, "Appearance", "Check box"),
                       P("checked", "Checked", PropType::Boolean, data, "false") };
    t << checkbox;

    TagDef toggle{ "toggle", "Toggle", "Common", "A switch that is on or off.", QSize(), false, false };
    toggle.props = { P("on", "On", PropType::Boolean, data, "false") };
    t << toggle;

    TagDef slider{ "slider", "Slider", "Common", "A value that the user drags.", QSize(120, 16), false, false };
    slider.props = { Int("min", "Minimum", data, 0, -32768, 32767), Int("max", "Maximum", data, 100, -32768, 32767),
                     Int("value", "Value", data, 0, -32768, 32767) };
    t << slider;

    TagDef progress{ "progress", "Progress bar", "Common", "Shows how far something has got.", QSize(120, 12), false, false };
    progress.props = { Int("min", "Minimum", data, 0, -32768, 32767), Int("max", "Maximum", data, 100, -32768, 32767),
                       Int("value", "Value", data, 40, -32768, 32767) };
    t << progress;

    TagDef field{ "textfield", "Text field", "Common", "A box where the user types.", QSize(140, 0), false, false };
    field.props = { P("text", "Text", PropType::Text, data), Int("capacity", "Capacity", data, 64, 1, 4096,
                                                                  "The most characters that fit.") };
    t << field;

    TagDef image{ "image", "Image", "Common", "A picture from your resources.", QSize(48, 48), false, false };
    image.props = { P("src", "Source", PropType::Image, data, {}, "The name of an image resource.") };
    t << image;

    TagDef separator{ "separator", "Separator", "Containers", "A thin dividing line.", QSize(120, 1), false, false };
    t << separator;

    return t;
}

}  // namespace

namespace Schema {

const QList<TagDef> &tags()
{
    static const QList<TagDef> all = makeTags();
    return all;
}

const TagDef *find(const QString &tag)
{
    for (const TagDef &t : tags())
        if (t.tag == tag) return &t;
    return nullptr;
}

QList<PropDef> propertiesFor(const QString &tag)
{
    QList<PropDef> out = commonProps();
    if (const TagDef *t = find(tag)) out += t->props;
    return out;
}

const PropDef *property(const QString &tag, const QString &name)
{
    static QHash<QString, QList<PropDef>> cache;
    auto it = cache.find(tag);
    if (it == cache.end()) it = cache.insert(tag, propertiesFor(tag));
    for (const PropDef &p : it.value())
        if (p.name == name) return &p;
    return nullptr;
}

QStringList categories()
{
    return { "Design", "Layout", "Appearance", "Data", "Behavior", "Events" };
}

}  // namespace Schema
