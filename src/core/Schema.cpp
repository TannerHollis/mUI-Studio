// SPDX-License-Identifier: GPL-3.0-only
#include "core/Schema.h"
#include "core/Document.h"

#include <QHash>

#include <algorithm>
#include <QRegularExpression>
#include "mui/mui_rt_schema.h"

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

PropDef Empty(PropDef p, QString says)
{
    p.noValue = std::move(says);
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
        P("class", "Class", PropType::Text, design, {}, "Class names separated by spaces. The rules in the style element of the screen set the look from them."),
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
        P("goto", "Go to screen", PropType::Screen, behavior, {}, "A click shows this screen, and needs no script. Empty stays on this one."),
        P("back", "Go back", PropType::Boolean, behavior, "false", "A click returns to the screen that came before."),
        Choice("touch", "Touch", behavior, { "auto", "block", "pass" }, "auto", "Block takes touches. Pass lets them reach what is under this element. Auto passes for elements that only show something."),
        P("onclick", "On click", PropType::Handler, events),
        P("onchange", "On change", PropType::Handler, events),
        P("onsubmit", "On submit", PropType::Handler, events),
    };
}

QList<TagDef> makeTags()
{
    const QString data = QStringLiteral("Data"), behavior = QStringLiteral("Behavior");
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
    checkbox.props = { P("text", "Text", PropType::Text, "Text", "Check box"),
                       P("checked", "Checked", PropType::Boolean, data, "false") };
    t << checkbox;

    TagDef toggle{ "toggle", "Toggle", "Common", "A switch that is on or off.", QSize(), false, false };
    toggle.props = { P("on", "Checked", PropType::Boolean, data, "false", "On when the screen opens.") };
    t << toggle;

    TagDef slider{ "slider", "Slider", "Common", "A value that the user drags.", QSize(120, 16), false, false };
    slider.props = { Int("min", "Minimum", data, 0, -32768, 32767), Int("max", "Maximum", data, 100, -32768, 32767),
                     Int("value", "Value", data, 0, -32768, 32767) };
    t << slider;

    TagDef progress{ "progress", "Progress bar", "Common", "Shows how far something has got.", QSize(120, 12), false, false };
    progress.props = { Int("value", "Value", data, 0, 0, 100, "The runtime draws a progress bar from 0 to 100. Without a value it draws 0.") };
    t << progress;

    TagDef field{ "textfield", "Text field", "Common", "A box where the user types.", QSize(140, 0), false, false };
    field.props = { P("text", "Text", PropType::Text, "Text"), Int("capacity", "Max length", data, 64, 1, 4096,
                                                                  "The most characters that the user can type.") };
    t << field;

    TagDef listbox{ "listbox", "List box", "Common", "A list of rows. The user picks one, and drags to scroll.", QSize(120, 0), false, false };
    listbox.props = { P("items", "Items", PropType::Items, data, {}, "The rows of the list, in order. Up to 32."),
                      Int("selected", "Selected item", data, -1, -1, 31, "The number of the selected row, starting at 0. -1 selects none.") };
    listbox.defaults = { { "items", "One|Two|Three" } };
    t << listbox;

    TagDef combobox{ "combobox", "Combo box", "Common", "Shows one choice. A tap opens the list of them.", QSize(140, 0), false, false };
    combobox.props = { P("items", "Items", PropType::Items, data, {}, "The choices, in order. Up to 32."),
                       Int("selected", "Selected item", data, -1, -1, 31, "The number of the choice, starting at 0. -1 shows none.") };
    combobox.defaults = { { "items", "One|Two|Three" }, { "selected", "0" } };
    t << combobox;

    TagDef roller{ "roller", "Roller", "Common", "A wheel of choices that the user turns by dragging.", QSize(80, 0), false, false };
    roller.props = { P("items", "Items", PropType::Items, data, {}, "The choices, in order. Up to 32."),
                     Int("selected", "Selected item", data, 0, 0, 31, "The number of the choice in the middle, starting at 0.") };
    roller.defaults = { { "items", "One|Two|Three" } };
    t << roller;

    TagDef radio{ "radio", "Radio button", "Common", "One of a set of choices. Choosing one clears the others.", QSize(), false, false };
    radio.props = { P("text", "Text", PropType::Text, "Text", "Choice"),
                    Int("group", "Group", data, 0, 0, 255, "Buttons in the same container with the same number exclude each other."),
                    P("checked", "Checked", PropType::Boolean, data, "false") };
    radio.defaults = { { "text", "Choice" } };
    t << radio;

    TagDef textarea{ "textarea", "Text area", "Common", "A box where the user types more than one line.", QSize(160, 64), false, false };
    textarea.props = { P("text", "Text", PropType::Text, "Text"),
                       Int("capacity", "Max length", data, 128, 1, 4095, "The most characters that the user can type.") };
    t << textarea;

    TagDef arc{ "arc", "Arc", "Common", "A dial that shows a value, which the user can drag.", QSize(80, 80), false, false };
    arc.props = { Int("min", "Minimum", data, 0, -32768, 32767), Int("max", "Maximum", data, 100, -32768, 32767),
                  Int("value", "Value", data, 0, -32768, 32767),
                  Int("width", "Line width", "Appearance", 0, 0, 255, "The thickness of the arc in pixels. 0 uses the library's choice."),
                  P("readonly", "Read only", PropType::Boolean, behavior, "false", "The user can't drag it.") };
    arc.defaults = { { "value", "50" } };
    t << arc;

    TagDef spinner{ "spinner", "Spinner", "Common", "A turning arc that says the device is busy.", QSize(32, 32), false, false };
    spinner.props = { Int("period", "Turn time", data, 1000, 1, 65535, "Milliseconds for one turn.") };
    t << spinner;

    TagDef scrollbar{ "scrollbar", "Scroll bar", "Common", "Shows and moves a position. It can follow a scroll view.", QSize(12, 80), false, false };
    scrollbar.props = { P("for", "Scroll view", PropType::Text, data, {}, "The name of a scroll view that comes before the bar, in the same container. Empty for a bar of its own."),
                        Int("total", "Total", data, 100, 0, 32767), Int("page", "Page", data, 10, 0, 32767, "How much of the total is in view."),
                        Int("value", "Value", data, 0, 0, 32767) };
    t << scrollbar;

    TagDef tooltip{ "tooltip", "Tooltip", "Common", "A hint that shows while the user holds another element.", QSize(), false, false };
    tooltip.popup = true;
    tooltip.props = { P("for", "For element", PropType::Text, data, {}, "The name of an element that comes before the tooltip, in the same container."),
                      P("text", "Text", PropType::Text, "Text", "Hint"),
                      Int("delay", "Delay", data, 500, 0, 65535, "Milliseconds of holding before it shows.") };
    tooltip.defaults = { { "text", "Hint" } };
    t << tooltip;

    TagDef chart{ "chart", "Chart", "Common", "A line or bar chart of up to three series of numbers.", QSize(160, 80), false, false };
    chart.props = { P("values", "Values", PropType::Text, data, {}, "Numbers with commas between them, such as 1,5,3. A | starts another series."),
                    P("colors", "Colors", PropType::Text, "Appearance", {}, "One color for each series, such as red|#00f."),
                    Choice("type", "Type", "Appearance", { "line", "bar" }, "line"),
                    Int("points", "Points", data, 20, 2, 1024, "How many points a series has. When you don't set it, the chart uses the number of values."),
                    Int("min", "Minimum", data, 0, -32768, 32767), Int("max", "Maximum", data, 100, -32768, 32767),
                    Int("grid", "Grid lines", "Appearance", 0, 0, 255) };
    chart.defaults = { { "values", "20,45,30,70,55" } };
    t << chart;

    TagDef scrollview{ "scrollview", "Scroll view", "Containers", "An area that the user drags to see the elements that don't fit.", QSize(160, 100), true };
    t << scrollview;

    TagDef image{ "image", "Image", "Common", "A picture from your resources.", QSize(48, 48), false, false };
    image.props = { P("src", "Source", PropType::Image, data, {}, "The name of an image resource.") };
    t << image;

    TagDef separator{ "separator", "Separator", "Containers", "A thin dividing line.", QSize(120, 1), false, false };
    t << separator;

    TagDef tabview{ "tabview", "Tab view", "Containers", "Tabs above pages. Each tab holds the elements of its page.", QSize(200, 120), true };
    tabview.props = { P("@tabs", "Tabs", PropType::Tabs, data, {}, "The tabs, in order. Each is a page that holds elements. Add, remove, and move them here, and double-click a name to change it."),
                      Int("selected", "First tab shown", data, 0, 0, 255, "The number of the tab that shows first, starting at 0.") };
    tabview.children = { "tab", "tab" };
    t << tabview;

    TagDef tab{ "tab", "Tab", {}, "A page of a tab view. Put its elements inside it.", QSize(), true };
    tab.props = { P("title", "Title", PropType::Text, "Text", "Tab") };
    tab.defaults = { { "title", "Tab %1" } };
    t << tab;

    TagDef dialog{ "dialog", "Dialog", "Common", "A message box that opens in the middle of the screen.", QSize() };
    dialog.popup = true;
    dialog.props = {
        P("title", "Title", PropType::Text, "Text", {}),
        P("message", "Message", PropType::Text, "Text", {}),
        P("buttons", "Buttons", PropType::Buttons, "Text", "OK", "Button names, separated by commas. Up to 6 fit."),
        P("open", "Open", PropType::Boolean, behavior, "false", "A dialog is closed until it is open. Studio draws every dialog open."),
        P("onchoice", "On choice", PropType::Handler, "Events", {}, "Runs when the user answers. Read who->choice for the button number, or -1 for Esc."),
    };
    dialog.defaults = { { "title", "Title" }, { "message", "Message" }, { "buttons", "OK" }, { "open", "true" } };
    t << dialog;

    // The layout tags. A row and a column are the two flex containers.
    // How a container places its children is a group of its own, apart from where the container is.
    const QString layoutCat = QStringLiteral("Children");
    const QStringList justify = { "start", "center", "end", "between", "around" }, across = { "start", "center", "end", "stretch" };
    auto flex = [&](const char *tag, const char *title, const char *help, QSize size) {
        TagDef d{ tag, title, "Layout", help, size, true };
        d.layout = true;
        d.props = {
            Int("gap", "Gap", layoutCat, 0, 0, 255, "Pixels between the children."),
            Int("padding", "Padding", layoutCat, 0, 0, 255, "Pixels inside the edge."),
            Choice("justify", "Along", layoutCat, justify, "start", "Where the children sit along the container."),
            Choice("align", "Across", layoutCat, across, "start", "Where the children sit across the container."),
            P("wrap", "Wrap lines", PropType::Boolean, layoutCat, "false", "Starts a new line when a child doesn't fit."),
            P("autosize", "Fit content", PropType::Boolean, layoutCat, {}, "Sizes the container to fit its children."),
        };
        d.defaults = { { "gap", "8" } };
        return d;
    };
    t << flex("row", "Row", "Places its children side by side, in the order of the document.", QSize(200, 40));
    t << flex("column", "Column", "Places its children one under another, in the order of the document.", QSize(140, 120));
    TagDef grid{ "grid", "Grid", "Layout", "Places its children in rows and columns.", QSize(220, 70), true };
    grid.layout = true;
    grid.props = {
        P("rows", "Row heights", PropType::Tracks, layoutCat, {}, "The height of each row, such as 28,28 or 40,1fr. 2fr is two shares of the space that is left."),
        P("cols", "Column widths", PropType::Tracks, layoutCat, {}, "The width of each column, such as 100,1fr."),
        Int("gap", "Gap", layoutCat, 0, 0, 255, "Pixels between the cells."),
    };
    grid.defaults = { { "rows", "28,28" }, { "cols", "1fr,1fr" }, { "gap", "8" } };
    t << grid;

    // The rules of a screen. They have a panel of their own, and they aren't in the toolbox.
    TagDef style{ "style", "Style rules", {}, "Rules that set the look of every element with a tag or a class.", QSize() };
    style.hasText = true;
    style.textLabel = QStringLiteral("Rules");
    t << style;

    TagDef keyboard{ "keyboard", "Keyboard", "Common", "An on-screen keyboard that types into the focused element.", QSize(160, 0) };
    t << keyboard;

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

// The runtime's table is the one place that knows the default and the range of an attribute. Studio takes both from it, so a number
// that the runtime changes is changed here too, and the panel never shows a range that the runtime doesn't use.
static void fromRuntime(PropDef &p, const QString &tag, const QString &parentTag)
{
    const mui_rt_schema_row_t *best = nullptr;
    for (size_t i = 0, n = mui_rt_schema_count(); i < n; ++i) {
        const mui_rt_schema_row_t *r = mui_rt_schema_at(i);
        if (r->kind != MUI_RT_SCHEMA_ATTR || p.name != QLatin1String(r->name)) continue;
        const bool own = tag == QLatin1String(r->tag);
        if (!own && QLatin1String(r->tag) != QLatin1String("*")) continue;
        if (r->parent && !parentTag.isEmpty() && !QString::fromLatin1(r->parent).split(',').contains(parentTag)) continue;
        if (!best || own) best = r;
    }
    if (!best) return;
    static const QRegularExpression range(QStringLiteral("^(-?\\d+)\\.\\.(-?\\d+)$"));
    if (best->range) {
        const auto m = range.match(QString::fromLatin1(best->range));
        if (m.hasMatch()) {
            p.min = m.captured(1).toInt();
            p.max = m.captured(2).toInt();
        }
    }
    if (best->def && *best->def) p.fallback = QString::fromLatin1(best->def);
}

QList<PropDef> propertiesFor(const QString &tag, const QString &parentTag)
{
    if (tag == QLatin1String("style")) return {};         // only its rules, which have their own panel
    QList<PropDef> out = commonProps();
    const bool placed = placesChildren(parentTag);
    if (placed) {
        // The layout decides where a child goes, so it has no position of its own.
        out.removeIf([](const PropDef &p) { return p.name == "x" || p.name == "y"; });
        for (const PropDef &p : childProperties())
            if (p.parents.contains(parentTag)) out.append(p);
    }
    const TagDef *t = find(tag);
    if (t && t->popup) {
        static const QStringList layout = { "x", "y", "w", "h" };
        out.erase(std::remove_if(out.begin(), out.end(), [](const PropDef &p) { return layout.contains(p.name); }), out.end());
    }
    if (t) out += t->props;
    for (PropDef &p : out) fromRuntime(p, tag, parentTag);
    return out;
}

bool placesChildren(const QString &tag)
{
    const TagDef *t = find(tag);
    return t && t->layout;
}

const QList<PropDef> &childProperties()
{
    static const QList<PropDef> all = [] {
        const QString cat = QStringLiteral("Layout");
        const QStringList flex = { "row", "column" }, grid = { "grid" };
        auto in = [](PropDef p, const QStringList &parents) { p.parents = parents; return p; };
        return QList<PropDef>{
            in(Int("grow", "Grow", cat, 0, 0, 255, "A share of the space that is left."), flex),
            in(Int("margin", "Margin", cat, 0, 0, 255, "Pixels on every side."), flex),
            in(Empty(Choice("self", "Align self", cat, { "start", "center", "end", "stretch" }, {}, "Overrides the container's Across for this child."), QStringLiteral("(from container)")), flex),
            in(Int("row", "Row", cat, 0, 0, 255, "The row of the grid, starting at 0."), grid),
            in(Int("col", "Column", cat, 0, 0, 255, "The column of the grid, starting at 0."), grid),
            in(Int("row-span", "Row span", cat, 1, 1, 255), grid),
            in(Int("col-span", "Column span", cat, 1, 1, 255), grid),
            in(Choice("cell", "Cell", cat, { "fill", "center", "left", "right", "top", "bottom", "top-left", "top-right", "bottom-left", "bottom-right" }, {}, "How it sits in its cells."), grid),
        };
    }();
    return all;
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

QStringList drawnStyle(const QString &tag)
{
    // The table "What a tag draws" in docs/RUNTIME_TAGS.md. A test reads that table and compares.
    static const QHash<QString, QStringList> table = {
        { "mui", {} }, { "row", {} }, { "column", {} }, { "grid", {} }, { "separator", {} }, { "image", {} },
        { "panel", { "bg", "radius", "border", "border-color", "shadow" } },
        { "tab", { "bg", "radius", "border", "border-color", "shadow" } },
        { "dialog", { "radius", "border", "border-color", "shadow" } },
        { "label", { "color", "font" } },
        { "button", { "bg", "color", "radius", "border", "border-color", "shadow", "font" } },
        { "checkbox", { "bg", "color", "font" } },
        { "toggle", { "bg" } },
        { "slider", { "bg" } },
        { "progress", { "bg", "radius" } },
        { "textfield", { "bg", "color", "font" } },
        { "tabview", { "bg", "color" } },
        { "keyboard", { "bg", "color" } },
        { "listbox", { "bg", "color", "font" } },
        { "combobox", { "bg", "color", "font" } },
        { "roller", { "bg", "color", "font" } },
        { "radio", { "bg", "color", "font" } },
        { "textarea", { "bg", "color", "font" } },
        { "arc", { "bg" } },
        { "spinner", { "bg" } },
        { "scrollbar", { "bg", "color", "radius" } },
        { "tooltip", { "color" } },
        { "chart", { "bg", "color" } },
        { "scrollview", {} },
    };
    auto it = table.constFind(tag);
    return it == table.constEnd() ? QStringList{ "bg", "color", "radius", "border", "border-color", "shadow", "font" } : it.value();
}

QStringList linkProblems(const Node *root, const QString &screen)
{
    QStringList out;
    std::function<void(const Node *)> walk = [&](const Node *parent) {
        QHash<QString, QString> earlier;      // the ids before this child, with their tags
        for (const Node *n : parent->children) {
            if (!n->isElement()) continue;
            const bool bar = n->tag == QLatin1String("scrollbar"), tip = n->tag == QLatin1String("tooltip");
            const QString target = n->attr(QStringLiteral("for"));
            if (tip && !earlier.contains(target))
                out << QObject::tr("%1: A tooltip needs “for” to name an element before it, in the same container.").arg(screen);
            else if (bar && !target.isEmpty() && earlier.value(target) != QLatin1String("scrollview"))
                out << QObject::tr("%1: The scroll bar’s “for” must name a scroll view before it, in the same container.").arg(screen);
            const QString id = n->attr(QStringLiteral("id"));
            if (!id.isEmpty()) earlier.insert(id, n->tag);
            walk(n);
        }
    };
    if (root) walk(root);
    return out;
}

QStringList notUsedBy(const QString &tag)
{
    static const QStringList style = { "bg", "color", "radius", "border", "border-color", "shadow", "font" };
    if (!find(tag)) return {};
    QStringList out;
    const QStringList drawn = drawnStyle(tag);
    for (const QString &s : style)
        if (!drawn.contains(s)) out << s;
    // A handler for an event that the tag never sends would never run. Every tag gets a click: a tap on it, or one that
    // comes up from inside it (MUI_USE_TOUCH_EXTRAS). So onclick, goto, and back are always used.
    static const QList<std::pair<QString, QString>> handlers = { { "onchange", "change" }, { "onsubmit", "submit" } };
    for (const auto &h : handlers) {
        bool sends = false;
        for (size_t i = 0, n = mui_rt_schema_count(); i < n && !sends; ++i) {
            const mui_rt_schema_row_t *r = mui_rt_schema_at(i);
            sends = r->kind == MUI_RT_SCHEMA_SENDS && tag == QLatin1String(r->tag) && h.second == QLatin1String(r->name);
        }
        if (!sends) out << h.first;
    }
    return out;
}

QStringList categories()
{
    return { "Design", "Layout", "Children", "Appearance", "Text", "Data", "Behavior", "Events" };
}

}  // namespace Schema
