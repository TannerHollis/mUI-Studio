#include "mui/mui_bundle.h"
#include "core/Schema.h"
#include "core/StaticExporter.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <functional>
#include <memory>
#include <vector>

#include "core/Document.h"
#include "core/StyleRules.h"
#include "core/Exporter.h"
#include "core/RuntimeNeeds.h"
#include "core/ScriptStarter.h"
#include "core/PoolEstimate.h"
#include "core/TargetProfile.h"
#include "core/ScriptProgram.h"
#include "core/XmlIO.h"

namespace StaticExporter {
namespace {

// What the typed scripts need from ui.c: their handlers, and the elements that they name. It reads and writes a widget
// as the runtime does (rt/src/mui_rt_props.c), for the members that the compiler knows.
const char *const kElementGlue = R"(/* ---- the scripts */

static void ui_script_call(const char *name, const char *id)
{
    if (!id[0] && g_target) id = "~self";       /* an element with no id can still be `self` */
    const int32_t self = id[0] ? muis_element(id) : -1;
    if (muis_call(name, "ve", &self) || muis_fault != MUIS_OK) return;
    muis_call(name, "v", NULL);
}

static mui_obj_t *ui_element(const char *id)
{
    const ui_element_t *e = g_current ? g_current->elements : NULL;
    if (!strcmp(id, "~self")) return g_target && mui_obj_valid(g_target) ? g_target : NULL;
    for (; e && e->id; e++)
        if (!strcmp(e->id, id)) return *e->object && mui_obj_valid(*e->object) ? *e->object : NULL;
    return NULL;
}

bool muis_element_get(const char *id, const char *n, int32_t *number, const char **text)
{
    mui_obj_t *o = ui_element(id);
    if (!o) return false;
    if (!strcmp(n, "x")) *number = o->rect.x;
    else if (!strcmp(n, "y")) *number = o->rect.y;
    else if (!strcmp(n, "w")) *number = o->rect.w;
    else if (!strcmp(n, "h")) *number = o->rect.h;
    else if (!strcmp(n, "hidden")) *number = (o->flags & MUI_F_HIDDEN) != 0;
    else if (!strcmp(n, "enabled")) *number = !(o->flags & MUI_F_DISABLED);
#if MUI_CFG_OPACITY
    else if (!strcmp(n, "opacity")) *number = mui_obj_opacity(o);
#endif
#if MUI_USE_DIALOG
    else if (!strcmp(n, "choice") && mui_is_dialog(o)) *number = mui_dialog_choice(o);
#endif
    else if (!strcmp(n, "text")) {
        *text = NULL;
#if MUI_USE_TEXTAREA
        if (mui_is_textarea(o)) *text = mui_textarea_text(o);
#endif
#if MUI_USE_LABEL
        if (mui_is_label(o)) *text = mui_label_text(o);
#endif
#if MUI_USE_BUTTON
        if (mui_is_button(o)) *text = mui_button_text(o);
#endif
#if MUI_USE_TEXTFIELD
        if (mui_is_textfield(o)) *text = mui_textfield_text(o);
#endif
        return *text != NULL;
    }
#if MUI_USE_CHECKBOX
    else if (!strcmp(n, "checked") && mui_is_checkbox(o)) *number = mui_checkbox_checked(o);
#endif
#if MUI_USE_TOGGLE
    else if (!strcmp(n, "checked") && mui_is_toggle(o)) *number = mui_toggle_on(o);
#endif
#if MUI_USE_SLIDER
    else if (!strcmp(n, "value") && mui_is_slider(o)) *number = mui_slider_value(o);
#endif
#if MUI_USE_PROGRESS
    else if (!strcmp(n, "value") && mui_is_progress(o)) *number = mui_progress_value(o);
#endif
#if MUI_USE_TABVIEW
    else if (!strcmp(n, "selected") && mui_is_tabview(o)) *number = mui_tabview_selected(o);
#endif
#if MUI_USE_LISTBOX
    else if (!strcmp(n, "selected") && mui_is_listbox(o)) *number = mui_listbox_selected(o);
#endif
#if MUI_USE_COMBOBOX
    else if (!strcmp(n, "selected") && mui_is_combobox(o)) *number = mui_combobox_selected(o);
#endif
#if MUI_USE_ROLLER
    else if (!strcmp(n, "selected") && mui_is_roller(o)) *number = mui_roller_selected(o);
#endif
#if MUI_USE_RADIO
    else if (!strcmp(n, "checked") && mui_is_radio(o)) *number = mui_radio_selected(o);
#endif
#if MUI_USE_ARC
    else if (!strcmp(n, "value") && mui_is_arc(o)) *number = mui_arc_value(o);
#endif
#if MUI_USE_SCROLLBAR
    else if (!strcmp(n, "value") && mui_is_scrollbar(o)) *number = mui_scrollbar_value(o);
#endif
    else return false;
    return true;
}

bool muis_element_set(const char *id, const char *n, int32_t v, const char *text)
{
    mui_obj_t *o = ui_element(id);
    if (!o) return false;
    int32_t was = 0;                /* bindings write on every tick, so skip what changes nothing */
    const char *old = NULL;
    if (muis_element_get(id, n, &was, &old) && (text ? old && !strcmp(old, text) : !old && was == v)) return true;
    if (text) {
        if (strcmp(n, "text")) return false;
#if MUI_USE_LABEL
        if (mui_is_label(o)) { mui_label_set_text(o, text); return true; }
#endif
#if MUI_USE_BUTTON
        if (mui_is_button(o)) { mui_button_set_text(o, text); return true; }
#endif
#if MUI_USE_TEXTFIELD
        if (mui_is_textfield(o)) { mui_textfield_set(o, text); return true; }
#endif
#if MUI_USE_TEXTAREA
        if (mui_is_textarea(o)) { mui_textarea_set(o, text); return true; }
#endif
        return false;
    }
    if (!strcmp(n, "x")) mui_obj_set_pos(o, (int16_t)v, o->rect.y);
    else if (!strcmp(n, "y")) mui_obj_set_pos(o, o->rect.x, (int16_t)v);
    else if (!strcmp(n, "w")) mui_obj_set_size(o, (int16_t)v, o->rect.h);
    else if (!strcmp(n, "h")) mui_obj_set_size(o, o->rect.w, (int16_t)v);
    else if (!strcmp(n, "hidden")) mui_obj_set_hidden(o, v != 0);
    else if (!strcmp(n, "enabled")) mui_obj_set_enabled(o, v != 0);
#if MUI_CFG_OPACITY
    else if (!strcmp(n, "opacity")) mui_obj_set_opacity(o, (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v));
#endif
#if MUI_USE_CHECKBOX
    else if (!strcmp(n, "checked") && mui_is_checkbox(o)) mui_checkbox_set(o, v != 0);
#endif
#if MUI_USE_TOGGLE
    else if (!strcmp(n, "checked") && mui_is_toggle(o)) mui_toggle_set(o, v != 0);
#endif
#if MUI_USE_SLIDER
    else if (!strcmp(n, "value") && mui_is_slider(o)) mui_slider_set(o, (int16_t)v);
#endif
#if MUI_USE_PROGRESS
    else if (!strcmp(n, "value") && mui_is_progress(o)) mui_progress_set(o, (int16_t)v);
#endif
#if MUI_USE_TABVIEW
    else if (!strcmp(n, "selected") && mui_is_tabview(o)) mui_tabview_select(o, (uint8_t)v);
#endif
#if MUI_USE_LISTBOX
    else if (!strcmp(n, "selected") && mui_is_listbox(o)) mui_listbox_select(o, (int16_t)v);
#endif
#if MUI_USE_COMBOBOX
    else if (!strcmp(n, "selected") && mui_is_combobox(o)) mui_combobox_select(o, (int16_t)v);
#endif
#if MUI_USE_ROLLER
    else if (!strcmp(n, "selected") && mui_is_roller(o)) mui_roller_select(o, (int16_t)v);
#endif
#if MUI_USE_RADIO
    else if (!strcmp(n, "checked") && mui_is_radio(o)) { if (v) mui_radio_select(o); }    /* another one clears it */
#endif
#if MUI_USE_ARC
    else if (!strcmp(n, "value") && mui_is_arc(o)) mui_arc_set(o, (int16_t)v);
#endif
#if MUI_USE_SCROLLBAR
    else if (!strcmp(n, "value") && mui_is_scrollbar(o)) mui_scrollbar_set(o, (int16_t)v);
#endif
    else return false;
    return true;
}

)";

struct Screen {
    QString name;               // the file name without the extension
    QString file;
    Document doc;
};

QString ident(const QString &s)
{
    QString out;
    for (QChar c : s) out += (c.unicode() < 128 && (c.isLetterOrNumber() || c == '_')) ? c : QLatin1Char('_');
    if (out.isEmpty() || out[0].isDigit()) out.prepend(QLatin1Char('_'));
    return out;
}

QString cString(const QString &s)
{
    QString out = QStringLiteral("\"");
    for (char ch : s.toUtf8()) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (c == '"') out += QStringLiteral("\\\"");
        else if (c == '\\') out += QStringLiteral("\\\\");
        else if (c == '?') out += QStringLiteral("\\?");
        else if (c >= 32 && c < 127) out += QChar(c);
        else out += QStringLiteral("\\%1").arg(int(c), 3, 8, QLatin1Char('0'));
    }
    return out + QLatin1Char('"');
}

bool parseInt(const QString &s, int *out)
{
    static const QRegularExpression re(QStringLiteral("^-?[0-9]{1,7}$"));
    if (!re.match(s).hasMatch()) return false;
    const int v = s.toInt();
    if (v > 1000000 || v < -1000000) return false;
    *out = std::clamp(v, -32768, 32767);      // the runtime keeps every number in 16 bits: 40000 is 32767
    return true;
}

bool parseColor(const QString &s, quint32 *out)
{
    if (s.startsWith(QLatin1Char('#'))) {
        bool ok = false;
        const QString h = s.mid(1);
        const quint32 v = h.toUInt(&ok, 16);
        if (!ok) return false;
        if (h.size() == 6) { *out = v & 0xFFFFFF; return true; }
        if (h.size() == 3) { *out = ((((v >> 8) & 15) * 17) << 16) | ((((v >> 4) & 15) * 17) << 8) | ((v & 15) * 17); return true; }
        return false;
    }
    static const QHash<QString, quint32> names = {
        { "black", 0x000000 }, { "white", 0xFFFFFF }, { "red", 0xD32F2F }, { "green", 0x388E3C }, { "blue", 0x1976D2 },
        { "yellow", 0xFBC02D }, { "orange", 0xF57C00 }, { "purple", 0x7B1FA2 }, { "gray", 0x808080 }, { "grey", 0x808080 },
        { "cyan", 0x00ACC1 }, { "magenta", 0xC2185B } };
    auto it = names.find(s);
    if (it == names.end()) return false;
    *out = it.value();
    return true;
}

// What a bare, true, 1 or yes attribute means to the runtime.
bool parseBool(const Node *n, const QString &name, bool fallback)
{
    const Attr *a = n->find(name);
    if (!a) return fallback;
    const QString &v = a->value;
    if (v.isEmpty() || v == QLatin1String("true") || v == QLatin1String("1") || v == QLatin1String("yes")) return true;
    if (v == QLatin1String("false") || v == QLatin1String("0") || v == QLatin1String("no")) return false;
    return fallback;
}

int attrInt(const Node *n, const QString &name, int fallback)
{
    int v;
    return n->has(name) && parseInt(n->attr(name), &v) ? v : fallback;
}

// The attributes that a widget stores in one byte (radius, border, shadow, gap, padding, grow, margin, row, col) are limited to
// 0 to 255 as the runtime does, so that radius="300" is 255 and not 44.
int attrU8(const Node *n, const QString &name, int fallback)
{
    return std::clamp(attrInt(n, name, fallback), 0, 255);
}

int attrRange(const Node *n, const QString &name, int fallback, int lo, int hi)
{
    return std::clamp(attrInt(n, name, fallback), lo, hi);
}

// Reads track sizes such as "40, 1fr, 2fr" the way the runtime does: pixels, or shares of what is left.
// The result is a list of C initializers. An empty list is one track that fills the space.
QStringList parseTracks(const QString &text, int max = 16)
{
    QStringList out;
    const QByteArray b = text.toLatin1();
    const char *p = b.constData();
    while (*p && out.size() < max) {
        while (*p == ' ' || *p == ',') p++;
        if (!*p) break;
        int v = 0;
        bool any = false;
        while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); any = true; p++; if (v > 30000) v = 30000; }
        if (!any) break;
        if (p[0] == 'f' && p[1] == 'r') { out << QStringLiteral("MUI_FR(%1)").arg(v ? v : 1); p += 2; }
        else out << QString::number(v);
    }
    if (out.isEmpty()) out << QStringLiteral("MUI_FR(1)");
    return out;
}

QString hex(quint32 v) { return QString::asprintf("0x%06X", v); }

bool writeText(const QString &path, const QString &text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(text.toUtf8());
    return true;
}

// What the screens use, which decides what config.h turns on.
struct Usage {
    QSet<QString> tags;
    bool style = false, border = false, shadow = false, opacity = false;
    bool panelNone = false;     // a panel with bg="none"
    bool flexWrap = false, flexAutosize = false;
    bool nav = false;           // a goto or back attribute
};

struct ScreenCode {
    QString name, sid;
    QString tables;             // handler tables, before the create function
    QString body;               // the statements of the create function
    QStringList globals;        // declarations of the id pointers, and the style blocks
    QStringList publicIds;      // the id pointers that ui.h declares
    QStringList popups;         // the pointers to dialogs, which the screen deletes when it closes
    QStringList ids;            // the ids, in order
    int count = 0;              // the number of elements
    QString idSid;              // the screen's name in the id pointers, which a template shares with its screen
    QStringList idAssigned;     // the id pointers that the code sets
    QString after;              // functions that follow the create function: the templates
    bool fragment = false;      // the code of a template
};

// The rest of what the typed scripts ask of the firmware: timers, screen changes, and elements.
const char *const kSystemGlue = R"(/* ---- what else the scripts ask for */

#ifndef UI_TIMERS
#define UI_TIMERS 8               /* Timers that run at once. */
#endif

static struct { int id; uint32_t ms, left; bool every; char name[24]; } g_timers[UI_TIMERS];
static int g_timer_id;

/* ---- rows that items() gave, and handlers that on() attached */

#ifndef UI_ROWS
#define UI_ROWS 8                 /* List boxes, combo boxes, and rollers with rows from a script. */
#endif
#ifndef UI_ON
#define UI_ON 8                   /* Elements with a handler from a script. */
#endif

static struct { mui_obj_t *obj; void *block; } g_rows[UI_ROWS];
static struct {
    mui_obj_t *obj;
    ui_handlers_t handlers;
#ifdef UI_DIALOGS
    ui_dialog_t dialog;
#endif
    char id[32], name[3][32];
} g_on[UI_ON];
static uint32_t g_millis;

static bool ui_on_used(int i)
{
    const mui_obj_t *o = g_on[i].obj;
    if (!o || !mui_obj_valid(o)) return false;
#ifdef UI_DIALOGS
    if (o->user == &g_on[i].dialog) return true;
#endif
    return o->user == &g_on[i].handlers;
}

/* Sets or, with no name, removes the handler of one event. */
static bool ui_on(mui_obj_t *o, const char *id, int ev, const char *name)
{
    const ui_handlers_t *now = NULL;
    if (o->cb == ui_dispatch) now = (const ui_handlers_t *)o->user;
#ifdef UI_DIALOGS
    if (o->cb == ui_dialog_dispatch) now = ((const ui_dialog_t *)o->user)->handlers;
#endif
    if (!name && !now) return true;
    if (name && strlen(name) >= sizeof g_on[0].name[0]) return false;
    int at = -1;
    for (int i = 0; i < UI_ON; i++)
        if (g_on[i].obj == o && ui_on_used(i)) at = i;
    if (at < 0) {
        for (int i = 0; at < 0 && i < UI_ON; i++)
            if (!ui_on_used(i)) at = i;
        if (at < 0) {
            muis_print("on(): no room for another element. Build with a larger UI_ON.");
            return false;
        }
        memset(&g_on[at], 0, sizeof g_on[at]);
        if (now) g_on[at].handlers = *now;
        else if (strcmp(id, "~self") && strlen(id) < sizeof g_on[at].id) strcpy(g_on[at].id, id);
        if (!now) g_on[at].handlers.id = g_on[at].id;
        g_on[at].obj = o;
    }
    g_on[at].handlers.hook[ev] = NULL;
    g_on[at].handlers.script[ev] = name ? strcpy(g_on[at].name[ev], name) : NULL;
#ifdef UI_DIALOGS
    if (o->cb == ui_dialog_dispatch) {
        if (o->user != &g_on[at].dialog) g_on[at].dialog = *(const ui_dialog_t *)o->user;
        g_on[at].dialog.handlers = &g_on[at].handlers;
        mui_obj_set_callback(o, ui_dialog_dispatch, &g_on[at].dialog);
        return true;
    }
#endif
    mui_obj_set_callback(o, ui_dispatch, &g_on[at].handlers);
    return true;
}

/* Gives a list its rows from the text "a|b|c", and keeps a copy of them. */
static bool ui_items(mui_obj_t *o, const char *text)
{
    void (*set)(mui_obj_t *, const char *const *, uint16_t) = NULL;
#if MUI_USE_LISTBOX
    if (mui_is_listbox(o)) set = mui_listbox_set_items;
#endif
#if MUI_USE_COMBOBOX
    if (mui_is_combobox(o)) set = mui_combobox_set_items;
#endif
#if MUI_USE_ROLLER
    if (mui_is_roller(o)) set = mui_roller_set_items;
#endif
    if (!set) return false;
    int at = -1;
    for (int i = 0; i < UI_ROWS; i++)
        if (g_rows[i].obj == o) at = i;
    for (int i = 0; at < 0 && i < UI_ROWS; i++)
        if (!g_rows[i].obj || !mui_obj_valid(g_rows[i].obj)) at = i;
    if (at < 0) {
        muis_print("items(): no room for another list. Build with a larger UI_ROWS.");
        return false;
    }
    const size_t len = strlen(text);
    size_t count = len ? 1 : 0;
    for (size_t i = 0; i < len; i++) count += text[i] == '|';
    if (count > 32) count = 32;
    const char **rows = (const char **)mui_malloc(count * sizeof *rows + len + 1);
    if (!rows) return false;
    char *p = (char *)(rows + count);
    memcpy(p, text, len + 1);
    for (size_t i = 0; i < count; i++) {
        rows[i] = p;
        p = strchr(p, '|');
        if (p) *p++ = 0;
    }
    set(o, rows, (uint16_t)count);
    mui_free(g_rows[at].block);
    g_rows[at].block = (void *)rows;
    g_rows[at].obj = o;
    return true;
}

/* A screen that goes away takes its timers, rows, and handlers with it. */
static void ui_timers_clear(void)
{
    for (int i = 0; i < UI_ROWS; i++) mui_free(g_rows[i].block);
    memset(g_rows, 0, sizeof g_rows);
    memset(g_on, 0, sizeof g_on);
    memset(g_timers, 0, sizeof g_timers);
}

static void ui_timers_run(uint32_t ms)
{
    g_millis += ms;
    for (int i = 0; i < UI_TIMERS; i++) {
        if (!g_timers[i].id) continue;
        if (g_timers[i].left > ms) {
            g_timers[i].left -= ms;
            continue;
        }
        char name[24];
        memcpy(name, g_timers[i].name, sizeof name);
        if (g_timers[i].every) g_timers[i].left = g_timers[i].ms;
        else g_timers[i].id = 0;
        ui_script_call(name, "");
    }
}

#if MUI_CFG_ANIM
static void ui_set_value(void *target, int32_t v)
{
    mui_obj_t *o = (mui_obj_t *)target;
    if (!mui_obj_valid(o)) return;
#if MUI_USE_SLIDER
    if (mui_is_slider(o)) mui_slider_set(o, (int16_t)v);
#endif
#if MUI_USE_PROGRESS
    if (mui_is_progress(o)) mui_progress_set(o, (int16_t)v);
#endif
#if MUI_USE_ARC
    if (mui_is_arc(o)) mui_arc_set(o, (int16_t)v);
#endif
#if MUI_USE_SCROLLBAR
    if (mui_is_scrollbar(o)) mui_scrollbar_set(o, (int16_t)v);
#endif
}
#endif

static bool ui_animate(const char *id, const char *n, int32_t to, int32_t ms, int32_t easing)
{
    mui_obj_t *o = ui_element(id);
    int32_t from = 0;
    const char *text = NULL;
    if (!o || ms < 0 || ms > 65535 || !muis_element_get(id, n, &from, &text) || text) return false;
#if MUI_CFG_ANIM
    /* the order of the names that animate() takes */
    static const mui_ease_t eases[] = {
        MUI_EASE_LINEAR, MUI_EASE_IN, MUI_EASE_OUT, MUI_EASE_IN_OUT,
#if MUI_CFG_EASING_EXTRA
        MUI_EASE_OVERSHOOT, MUI_EASE_BOUNCE
#endif
    };
    const mui_ease_t ease = (uint32_t)easing < sizeof eases / sizeof eases[0] ? eases[easing] : MUI_EASE_OUT;
    if (!strcmp(n, "x")) return mui_obj_animate(o, MUI_PROP_X, to, (uint16_t)ms, ease);
    if (!strcmp(n, "y")) return mui_obj_animate(o, MUI_PROP_Y, to, (uint16_t)ms, ease);
    if (!strcmp(n, "w")) return mui_obj_animate(o, MUI_PROP_WIDTH, to, (uint16_t)ms, ease);
    if (!strcmp(n, "h")) return mui_obj_animate(o, MUI_PROP_HEIGHT, to, (uint16_t)ms, ease);
#if MUI_CFG_OPACITY
    if (!strcmp(n, "opacity")) return mui_obj_animate(o, MUI_PROP_OPACITY, to, (uint16_t)ms, ease);
#endif
    if (!strcmp(n, "value")) {
        mui_anim_t a;
        memset(&a, 0, sizeof a);
        a.target = o;
        a.set = ui_set_value;
        a.from = from;
        a.to = to;
        a.duration_ms = (uint16_t)ms;
        a.ease = ease;
        return mui_anim_start(&a);
    }
#else
    (void)easing;
#endif
    return muis_element_set(id, n, to, NULL);
}

bool muis_system(unsigned what, const int32_t *numbers, const char *const *texts, int32_t *result)
{
    switch (what) {
    case MUIS_SYS_AFTER:
    case MUIS_SYS_EVERY:
        for (int i = 0; numbers[0] >= 0 && i < UI_TIMERS; i++) {
            if (g_timers[i].id || strlen(texts[0]) >= sizeof g_timers[i].name) continue;
            g_timers[i].id = ++g_timer_id;
            g_timers[i].ms = g_timers[i].left = (uint32_t)numbers[0];
            g_timers[i].every = what == MUIS_SYS_EVERY;
            strcpy(g_timers[i].name, texts[0]);
            *result = g_timers[i].id;
            break;
        }
        return true;
    case MUIS_SYS_CANCEL:
        for (int i = 0; i < UI_TIMERS; i++)
            if (numbers[0] && g_timers[i].id == numbers[0]) {
                g_timers[i].id = 0;
                *result = 1;
            }
        return true;
    case MUIS_SYS_NAVIGATE:
        if (ui_find(texts[0])) {
            ui_navigate_request(texts[0]);
            *result = 1;
        }
        return true;
    case MUIS_SYS_BACK:
        if (g_depth > 0) {
            ui_navigate_request("");
            *result = 1;
        }
        return true;
    case MUIS_SYS_FIND:
        *result = ui_element(texts[0]) != NULL;
        return true;
    case MUIS_SYS_SOURCE: {         /* texts[0] is a buffer of 32 bytes for the id */
#if MUI_CFG_CLICK_UP
        const mui_obj_t *from = mui_event_source();
        const ui_element_t *e = from && g_current ? g_current->elements : NULL;
        for (; e && e->id; e++)
            if (*e->object == from && strlen(e->id) < 32) {
                strcpy((char *)texts[0], e->id);
                *result = 1;
                break;
            }
#endif
        return true;
    }
    case MUIS_SYS_MILLIS:
        *result = (int32_t)g_millis;
        return true;
    case MUIS_SYS_STOP:
#if MUI_CFG_CLICK_UP
        mui_event_stop();
#endif
        return true;
    default:
        break;
    }
    mui_obj_t *o = ui_element(texts[0]);
    if (!o) return false;
    switch (what) {
    case MUIS_SYS_ON:
        *result = ui_on(o, texts[0], numbers[0] % 3, texts[1]);
        return true;
    case MUIS_SYS_OFF:
        *result = ui_on(o, texts[0], numbers[0] % 3, NULL);
        return true;
    case MUIS_SYS_GET: {
        int32_t n = 0;
        const char *text = NULL;
        *result = muis_element_get(texts[0], texts[1], &n, &text) && !text ? n : 0;
        return true;
    }
    case MUIS_SYS_SET:
        *result = muis_element_set(texts[0], texts[1], numbers[0], NULL);
        return true;
    case MUIS_SYS_ITEMS:
        *result = ui_items(o, texts[1]);
        return true;
    case MUIS_SYS_FOCUS:
        mui_focus(o);
        *result = 1;
        return true;
    case MUIS_SYS_POINT_SET:        /* the series, the point or -1 to push, and the value */
    case MUIS_SYS_POINT:
#if MUI_USE_CHART
        if (mui_is_chart(o) && (uint32_t)numbers[0] <= 255 && numbers[1] >= -1 && numbers[1] <= 0xFFFF) {
            const uint8_t series = (uint8_t)numbers[0];
            if (what == MUIS_SYS_POINT_SET) {
                const int16_t v = (int16_t)(numbers[2] < -32768 ? -32768 : numbers[2] > 32767 ? 32767 : numbers[2]);
                if (numbers[1] < 0) mui_chart_push(o, series, v);
                else mui_chart_set(o, series, (uint16_t)numbers[1], v);
                *result = 1;
            } else *result = mui_chart_value(o, series, (uint16_t)numbers[1]);
            return true;
        }
#endif
        return false;
    case MUIS_SYS_REMOVE:
        mui_obj_delete(o);
        *result = 1;
        return true;
    case MUIS_SYS_CLEAR:
        while (o->child) mui_obj_delete(o->child);
        *result = 1;
        return true;
    case MUIS_SYS_ANIMATE:
        *result = ui_animate(texts[0], texts[1], numbers[0], numbers[1], numbers[2]);
        return true;
    case MUIS_SYS_IS: {
        static const char *const names[] = { "x", "y", "w", "h", "hidden", "enabled", "opacity", "checked", "value",
                                             "selected", "choice", "text" };
        int32_t n = 0;
        const char *text = NULL;
        if ((uint32_t)numbers[0] >= sizeof names / sizeof names[0]) return false;
        *result = muis_element_get(texts[0], names[numbers[0]], &n, &text);
        return true;
    }
    default:
        return false;
    }
}

)";

class Builder {
public:
    Builder(const Project &p, const StaticExportOptions &o, StaticExportReport &r) : m_p(p), m_o(o), m_r(r) {}

    void run()
    {
        if (!m_p.isOpen()) { m_r.errors << QObject::tr("Open a project first."); return; }
        m_r.outputDir = QDir(m_p.resolve(m_p.outputDir)).filePath(QStringLiteral("c"));
        if (m_p.screens.isEmpty()) { m_r.errors << QObject::tr("The project has no screens."); return; }
        for (const Targets::Violation &v : Targets::violations(m_p)) m_r.errors << v.text;
        if (!m_r.errors.isEmpty()) return;
        if (!loadScreens()) return;
        for (const Resource &res : m_p.resources) m_res.insert(res.name, &res);

        collectScripts();
        if (!m_r.errors.isEmpty()) return;
        if (!generateScripts()) return;

        for (const auto &s : m_screens) buildScreen(*s);
        for (const auto &t : m_templates) buildCopy(*t);
        if (!m_r.errors.isEmpty()) return;

        if (m_o.exportAssets) {
            const ExportReport er = Exporter::run(m_p, false);
            for (const QString &e : er.errors) m_r.errors << e;
            for (const QString &w : er.warnings) if (w != m_p.assetsWarning()) m_r.warnings << w;
            if (!er.ok) return;
            m_assets = er.assets;
            m_assetsHeader = er.headerPath;
        }
        if (!writeAll()) return;
        if (m_r.errors.isEmpty()) m_r.needs = RuntimeNeedsOf::scan(m_p).describe() + Pool::estimate(m_p).describe(m_p.target) + Targets::describe(m_p);
        m_r.ok = m_r.errors.isEmpty();
    }

private:
    // ---- loading

    bool loadScreens()
    {
        QSet<QString> names;
        for (const QString &rel : m_p.screens) {
            auto s = std::make_unique<Screen>();
            s->name = rel;
            s->file = rel;
            XmlResult parsed = XmlIO::parse(m_p.screenXml(rel));
            if (!parsed.ok()) { m_r.errors << QObject::tr("%1, line %2: %3").arg(rel).arg(parsed.errorLine).arg(parsed.error); continue; }
            s->doc.reset(parsed.root.release(), parsed.device);
            // The device has no rules, so the classes and the style element become attributes, as the runtime merges them.
            StyleRules::fold(s->doc.root());
            if (names.contains(ident(s->name))) { m_r.errors << QObject::tr("Two screens are named “%1”.").arg(s->name); continue; }
            names.insert(ident(s->name));
            m_screens.push_back(std::move(s));
        }
        for (const QString &key : m_p.templates) {
            auto s = std::make_unique<Screen>();
            s->name = key;                  // no screen name starts with "#"
            s->file = key;
            XmlResult parsed = XmlIO::parse(m_p.screenXml(key));
            if (!parsed.ok()) { m_r.errors << QObject::tr("The template %1, line %2: %3").arg(Project::templateName(key)).arg(parsed.errorLine).arg(parsed.error); continue; }
            s->doc.reset(parsed.root.release(), parsed.device);
            StyleRules::fold(s->doc.root());
            m_templates.push_back(std::move(s));
        }
        return m_r.errors.isEmpty();
    }

    // ---- scripts

    void collectScripts()
    {
        for (const auto &s : m_screens) {
            std::function<void(const Node *)> walk = [&](const Node *n) {
                for (const Node *c : n->children) {
                    if (!c->isElement()) continue;
                    if (c->tag == QLatin1String("script")) {
                        m_muis = m_muis || (c->attr(QStringLiteral("type")) == QLatin1String("muis") && ScriptStarter::hasCode(c->text));
                    } else {
                        walk(c);
                    }
                }
            };
            walk(s->doc.root());
            const QString old = tinyScriptProblem(s->doc.root(), s->name);
            if (!old.isEmpty()) m_r.errors << old;
        }
        for (const auto &t : m_templates) {
            for (const auto &script : typedScriptsOf(t->doc.root())) m_muis = m_muis || !script.second.trimmed().isEmpty();       // typedScriptsOf() leaves out comments only
            const QString old = tinyScriptProblem(t->doc.root(), Project::templateName(t->name));
            if (!old.isEmpty()) m_r.errors << old;
        }
        m_muis = m_muis || hasCode(m_p.globalScript);
    }

    // A global script with only comments, as a new project has, adds no script code to the export.
    bool hasCode(const QString &relative) const
    {
        if (relative.isEmpty()) return false;
        QFile f(m_p.resolve(relative));
        if (!f.open(QIODevice::ReadOnly)) return true;          // readScript() says why
        static const QRegularExpression comment(QStringLiteral("//[^\\n]*|/\\*.*?\\*/"), QRegularExpression::DotMatchesEverythingOption);
        return !QString::fromUtf8(f.readAll()).remove(comment).trimmed().isEmpty();
    }

    bool readScript(const QString &relative, QByteArray *out)
    {
        if (relative.isEmpty()) return true;
        QFile f(m_p.resolve(relative));
        if (!f.open(QIODevice::ReadOnly)) {
            m_r.errors << QObject::tr("Could not read %1.").arg(relative);
            return false;
        }
        *out = f.readAll();
        return true;
    }

    // The typed scripts become muis_scripts.c. This also notes which names a screen can give as a handler.
    bool generateTypedScripts()
    {
        ScriptProgram program;
        program.setAssets(m_p.dataNames());
        program.setNoFloat(m_p.noFloat);
        program.setWithout(Targets::scriptWithout(m_p.target, m_p.noFloat));
        QByteArray global, board;
        if (!readScript(m_p.globalScript, &global) || !readScript(m_p.boardFile, &board)) return false;
        program.setGlobal(global);
        program.setBoard(board);
        for (const auto &s : m_screens) {
            const auto scripts = typedScriptsOf(s->doc.root());
            QString why;
            const int number = program.addScreen(s->name, scripts, XmlIO::write(s->doc.root(), s->doc.device()).toUtf8(), &why);
            if (number < 0) {
                m_r.errors << why;
                return false;
            }
            m_screenNumbers.insert(s->name, number);
        }
        for (const auto &t : m_templates) {
            QString why;
            if (!program.addTemplate(Project::templateName(t->name), typedScriptsOf(t->doc.root()), XmlIO::write(t->doc.root(), t->doc.device()).toUtf8(), &why)) {
                m_r.errors << why;
                return false;
            }
        }
        const mui_sc_input_t in = program.input();
        mui_sc_c_t files{};
        const bool ok = mui_sc_emit_c(&in, &files);
        for (size_t i = 0; i < files.result.diag_count; ++i)
            (files.result.diags[i].warning ? m_r.warnings : m_r.errors) << program.describe(files.result.diags[i]);
        if (ok) {
            m_muisHeader = QString::fromUtf8(files.header);
            m_muisSource = QString::fromUtf8(files.source);
        }
        mui_sc_c_free(&files);
        if (!ok) return false;
        mui_sc_symbols_t symbols{};
        mui_sc_symbols(&in, &symbols);
        for (size_t i = 0; i < symbols.count; ++i) {
            const mui_sc_symbol_t &y = symbols.list[i];
            if (y.kind != MUI_SC_SYM_FUNCTION) continue;
            // A handler takes nothing, or the element.
            const QString type = QString::fromUtf8(y.type);
            const QString params = type.mid(type.indexOf(QLatin1Char('(')) + 1).chopped(1).trimmed();
            const bool fits = params.isEmpty() || (params.contains(QLatin1Char('*')) && !params.contains(QLatin1Char(',')));    // "button *who"
            for (const auto &s : m_screens)
                if (!y.screen || y.screen == m_screenNumbers.value(s->name)) m_typedFunctions[s->name].insert(QString::fromUtf8(y.name), fits);
            for (const auto &t : m_templates)
                if (!y.screen) m_typedFunctions[t->name].insert(QString::fromUtf8(y.name), fits);
        }
        mui_sc_symbols_free(&symbols);
        return true;
    }

    bool generateScripts() { return !m_muis || generateTypedScripts(); }

    // ---- one screen's widgets

    QString fontRef(const QString &value)
    {
        auto it = m_res.find(value);
        if (it == m_res.end() || (*it)->kind != Resource::Kind::Font) {
            m_r.errors << QObject::tr("%1: “%2” isn't a font resource.").arg(m_cur, value);
            return {};
        }
        m_usedRes.insert(value);
        return QStringLiteral("&ui_font_%1").arg(ident(value));
    }

    // A position or size: a number, or a percentage of the parent's extent.
    static QString dim(const QString &v, const QString &parentExtent, const QString &fallback)
    {
        if (v.isEmpty()) return fallback;
        int n;
        if (v.endsWith(QLatin1Char('%'))) {
            return parseInt(v.chopped(1), &n) ? QStringLiteral("(%1 * %2 / 100)").arg(parentExtent).arg(n) : fallback;
        }
        return parseInt(v, &n) ? QString::number(n) : fallback;
    }

    void buildScreen(Screen &s)
    {
        m_cur = s.name;
        ScreenCode sc;
        sc.name = s.name;
        sc.sid = ident(s.name);
        sc.idSid = sc.sid;
        const Node *root = s.doc.root();
        if (!root || root->tag != QLatin1String("mui")) {
            m_r.errors << QObject::tr("%1: The root element must be <mui>.").arg(s.name);
            return;
        }
        const QStringList links = Schema::linkProblems(root, s.name);
        if (!links.isEmpty()) { m_r.errors << links; return; }
        buildTree(s, sc, { root }, QStringLiteral("mui_screen()"), nullptr);
        m_codes.append(sc);
    }

    // The code for the elements of `roots`, under the C expression `parentExpr`. A template uses it too.
    // `rootVars` receives the C variable of each root.
    void buildTree(Screen &s, ScreenCode &sc, const std::vector<const Node *> &roots, const QString &parentExpr, QStringList *rootVars)
    {
        QSet<QString> seen;
        int counter = 0;
        QHash<const Node *, QString> variables;      // of the elements so far, for `for`
        auto targetOf = [&](const Node *n) {
            for (const Node *o : n->parent->children)
                if (o != n && variables.contains(o) && o->attr(QStringLiteral("id")) == n->attr(QStringLiteral("for"))) return variables.value(o);
            return QString();
        };

        std::function<void(const Node *, const QString &)> visit = [&](const Node *n, const QString &parent) {
            const QString v = QStringLiteral("o%1").arg(++counter);
            const int serial = counter;
            const QString tag = n->tag;
            variables.insert(n, v);
            m_usage.tags.insert(tag);
            if (tag == QLatin1String("tabview")) m_usage.tags.insert(QStringLiteral("panel"));
            QString &c = sc.body;
            auto L = [&](const QString &line) { c += QStringLiteral("    ") + line + QLatin1Char('\n'); };
            bool fitText = false;
            const bool isRoot = tag == QLatin1String("mui");

            if (isRoot) {
                L(QStringLiteral("%1 = mui_obj_new(%2, &mui_plain_class, sizeof(mui_obj_t));").arg(v, parent));
                L(QStringLiteral("if (!%1) return false;").arg(v));
                L(QStringLiteral("mui_obj_set_size(%1, mui_obj_screen_rect(%2).w, mui_obj_screen_rect(%2).h);").arg(v, parent));
                L(QStringLiteral("ui_%1_root = %2;").arg(sc.sid, v));
            } else if (tag == QLatin1String("panel")) {
                L(QStringLiteral("%1 = mui_panel_create(%2);").arg(v, parent));
            } else if (tag == QLatin1String("label")) {
                L(QStringLiteral("%1 = mui_label_create(%2, %3);").arg(v, parent, cString(n->attr(QStringLiteral("text")))));
                L(QStringLiteral("if (!%1) return false;").arg(v));
                const QString al = n->attr(QStringLiteral("align")), wr = n->attr(QStringLiteral("wrap"));
                if (!al.isEmpty()) L(QStringLiteral("mui_label_set_align(%1, %2);").arg(v, al == QLatin1String("center") ? "MUI_TEXT_CENTER" : al == QLatin1String("right") ? "MUI_TEXT_RIGHT" : "MUI_TEXT_LEFT"));
                if (!wr.isEmpty()) L(QStringLiteral("mui_label_set_wrap(%1, %2);").arg(v, wr == QLatin1String("words") ? "MUI_WRAP_WORDS" : wr == QLatin1String("ellipsis") ? "MUI_WRAP_ELLIPSIS" : "MUI_WRAP_NONE"));
                fitText = !n->text.trimmed().isEmpty();
            } else if (tag == QLatin1String("button")) {
                L(QStringLiteral("%1 = mui_button_create(%2, %3);").arg(v, parent, cString(n->attr(QStringLiteral("text")))));
                fitText = !n->text.trimmed().isEmpty();
            } else if (tag == QLatin1String("checkbox")) {
                L(QStringLiteral("%1 = mui_checkbox_create(%2, %3);").arg(v, parent, cString(n->attr(QStringLiteral("text")))));
                L(QStringLiteral("if (!%1) return false;").arg(v));
                if (parseBool(n, QStringLiteral("checked"), false)) L(QStringLiteral("mui_checkbox_set(%1, true);").arg(v));
            } else if (tag == QLatin1String("toggle")) {
                L(QStringLiteral("%1 = mui_toggle_create(%2);").arg(v, parent));
                L(QStringLiteral("if (!%1) return false;").arg(v));
                if (parseBool(n, QStringLiteral("on"), false)) L(QStringLiteral("mui_toggle_set(%1, true);").arg(v));
            } else if (tag == QLatin1String("slider")) {
                const int mn = attrInt(n, QStringLiteral("min"), 0), mx = attrInt(n, QStringLiteral("max"), 100);
                if (mx <= mn) { m_r.errors << QObject::tr("%1: A slider's max must be greater than its min.").arg(s.name); return; }
                L(QStringLiteral("%1 = mui_slider_create(%2, %3, %4);").arg(v, parent).arg(mn).arg(mx));
                L(QStringLiteral("if (!%1) return false;").arg(v));
                L(QStringLiteral("mui_slider_set(%1, %2);").arg(v).arg(attrInt(n, QStringLiteral("value"), mn)));
            } else if (tag == QLatin1String("progress")) {
                L(QStringLiteral("%1 = mui_progress_create(%2);").arg(v, parent));
                L(QStringLiteral("if (!%1) return false;").arg(v));
                L(QStringLiteral("mui_progress_set(%1, %2);").arg(v).arg(attrInt(n, QStringLiteral("value"), 0)));
            } else if (tag == QLatin1String("separator")) {
                L(QStringLiteral("%1 = mui_separator_create(%2);").arg(v, parent));
            } else if (tag == QLatin1String("textfield")) {
                const int cap = attrRange(n, QStringLiteral("capacity"), 64, 1, 4095);          // the runtime limits it too
                L(QStringLiteral("%1 = mui_textfield_create(%2, %3);").arg(v, parent).arg(cap));
                L(QStringLiteral("if (!%1) return false;").arg(v));
                if (n->has(QStringLiteral("text"))) L(QStringLiteral("mui_textfield_set(%1, %2);").arg(v, cString(n->attr(QStringLiteral("text")))));
            } else if (tag == QLatin1String("image")) {
                const QString src = n->attr(QStringLiteral("src"));
                auto it = m_res.find(src);
                if (it == m_res.end() || (*it)->kind != Resource::Kind::Image) {
                    m_r.errors << QObject::tr("%1: An image names “%2”, which isn't an image resource.").arg(s.name, src);
                    return;
                }
                m_usedRes.insert(src);
                L(QStringLiteral("%1 = mui_image_create(%2, &ui_image_%3);").arg(v, parent, ident(src)));
            } else if (tag == QLatin1String("listbox") || tag == QLatin1String("combobox") || tag == QLatin1String("roller")) {
                if (tag == QLatin1String("combobox")) m_usage.tags.insert(QStringLiteral("listbox"));      // the library's list
                L(QStringLiteral("%1 = mui_%2_create(%3);").arg(v, tag, parent));
                const QString items = n->attr(QStringLiteral("items"));
                if (!items.isEmpty()) {
                    QStringList quoted;
                    for (const QString &item : items.split(QLatin1Char('|')).mid(0, 32)) quoted << cString(item);      // the runtime's limit
                    const QString rows = QStringLiteral("k_%1_items%2").arg(sc.sid).arg(serial);
                    sc.tables += QStringLiteral("static const char *const %1[] = { %2 };\n").arg(rows, quoted.join(QStringLiteral(", ")));
                    L(QStringLiteral("if (!%1) return false;").arg(v));
                    L(QStringLiteral("mui_%1_set_items(%2, %3, %4);").arg(tag, v, rows).arg(quoted.size()));
                    L(QStringLiteral("mui_%1_select(%2, %3);").arg(tag, v).arg(attrInt(n, QStringLiteral("selected"), tag == QLatin1String("roller") ? 0 : -1)));
                }
            } else if (tag == QLatin1String("radio")) {
                L(QStringLiteral("%1 = mui_radio_create(%2, %3, %4);").arg(v, parent, cString(n->attr(QStringLiteral("text")))).arg(attrU8(n, QStringLiteral("group"), 0)));
                L(QStringLiteral("if (!%1) return false;").arg(v));
                if (parseBool(n, QStringLiteral("checked"), false)) L(QStringLiteral("mui_radio_select(%1);").arg(v));
            } else if (tag == QLatin1String("textarea")) {
                L(QStringLiteral("%1 = mui_textarea_create(%2, %3);").arg(v, parent).arg(attrRange(n, QStringLiteral("capacity"), 128, 1, 4095)));
                L(QStringLiteral("if (!%1) return false;").arg(v));
                if (n->has(QStringLiteral("text"))) L(QStringLiteral("mui_textarea_set(%1, %2);").arg(v, cString(n->attr(QStringLiteral("text")))));
            } else if (tag == QLatin1String("arc")) {
                const int mn = attrInt(n, QStringLiteral("min"), 0), mx = attrInt(n, QStringLiteral("max"), 100);
                if (mx <= mn) { m_r.errors << QObject::tr("%1: An arc's max must be greater than its min.").arg(s.name); return; }
                L(QStringLiteral("%1 = mui_arc_create(%2, %3, %4);").arg(v, parent).arg(mn).arg(mx));
                L(QStringLiteral("if (!%1) return false;").arg(v));
                L(QStringLiteral("mui_arc_set(%1, %2);").arg(v).arg(attrInt(n, QStringLiteral("value"), mn)));
                if (n->has(QStringLiteral("width"))) L(QStringLiteral("mui_arc_set_width(%1, %2);").arg(v).arg(attrU8(n, QStringLiteral("width"), 0)));
                if (parseBool(n, QStringLiteral("readonly"), false)) L(QStringLiteral("mui_arc_set_readonly(%1, true);").arg(v));
            } else if (tag == QLatin1String("spinner")) {
                L(QStringLiteral("%1 = mui_spinner_create(%2);").arg(v, parent));
                if (n->has(QStringLiteral("period"))) {
                    L(QStringLiteral("if (!%1) return false;").arg(v));
                    L(QStringLiteral("mui_spinner_set_period(%1, %2);").arg(v).arg(attrRange(n, QStringLiteral("period"), 1000, 1, 65535)));
                }
            } else if (tag == QLatin1String("scrollbar")) {
                L(QStringLiteral("%1 = mui_scrollbar_create(%2);").arg(v, parent));
                L(QStringLiteral("if (!%1) return false;").arg(v));
                L(QStringLiteral("mui_scrollbar_set_range(%1, %2, %3);").arg(v).arg(attrRange(n, QStringLiteral("total"), 100, 0, 32767)).arg(attrRange(n, QStringLiteral("page"), 10, 0, 32767)));
                L(QStringLiteral("mui_scrollbar_set(%1, %2);").arg(v).arg(attrRange(n, QStringLiteral("value"), 0, 0, 32767)));
                if (!n->attr(QStringLiteral("for")).isEmpty()) L(QStringLiteral("mui_scrollview_set_bar(%1, %2);").arg(targetOf(n), v));
            } else if (tag == QLatin1String("tooltip")) {
                if (sc.fragment) { m_r.errors << QObject::tr("%1: A template can't add a tooltip. Put it in the screen.").arg(s.name); return; }
                L(QStringLiteral("%1 = mui_tooltip_create(%2, %3, %4);").arg(v, targetOf(n), cString(n->attr(QStringLiteral("text")))).arg(attrRange(n, QStringLiteral("delay"), 500, 0, 65535)));
                const QString pop = QStringLiteral("pop_%1_%2").arg(sc.sid).arg(serial);
                sc.globals << QStringLiteral("static mui_obj_t *%1;").arg(pop);
                sc.popups << pop;
                L(QStringLiteral("%1 = %2;").arg(pop, v));
            } else if (tag == QLatin1String("chart")) {
                QList<QList<int>> series;
                int longest = 0;
                for (const QString &one : n->attr(QStringLiteral("values")).split(QLatin1Char('|'))) {
                    QList<int> values;
                    for (const QString &text : one.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
                        int value;
                        if (parseInt(text.trimmed(), &value)) values << qBound(-32767, value, 32767);
                    }
                    longest = qMax(longest, int(values.size()));
                    series << values;
                }
                const int count = qMin(3, int(series.size()));                       // MUI_CFG_CHART_SERIES_MAX
                const int points = attrRange(n, QStringLiteral("points"), longest > 1 ? longest : 20, 2, 1024);
                L(QStringLiteral("%1 = mui_chart_create(%2, %3, %4);").arg(v, parent).arg(points).arg(count));
                L(QStringLiteral("if (!%1) return false;").arg(v));
                if (n->attr(QStringLiteral("type")) == QLatin1String("bar")) L(QStringLiteral("mui_chart_set_type(%1, MUI_CHART_BAR);").arg(v));
                L(QStringLiteral("mui_chart_set_range(%1, %2, %3);").arg(v).arg(attrRange(n, QStringLiteral("min"), 0, -32768, 32767)).arg(attrRange(n, QStringLiteral("max"), 100, -32768, 32767)));
                L(QStringLiteral("mui_chart_set_grid(%1, %2);").arg(v).arg(attrU8(n, QStringLiteral("grid"), 0)));
                for (int i = 0; i < count; ++i)
                    for (int k = 0; k < series[i].size() && k < points; ++k)
                        L(QStringLiteral("mui_chart_set(%1, %2, %3, %4);").arg(v).arg(i).arg(k).arg(series[i][k]));
                const QStringList colors = n->attr(QStringLiteral("colors")).split(QLatin1Char('|'));
                for (int i = 0; i < colors.size() && i < count; ++i) {
                    quint32 color;
                    if (parseColor(colors[i], &color)) L(QStringLiteral("mui_chart_set_color(%1, %2, %3);").arg(v).arg(i).arg(hex(color)));
                }
            } else if (tag == QLatin1String("scrollview")) {
                L(QStringLiteral("%1 = mui_scrollview_create(%2);").arg(v, parent));
            } else if (tag == QLatin1String("keyboard")) {
                L(QStringLiteral("%1 = mui_keyboard_create(%2);").arg(v, parent));
            } else if (tag == QLatin1String("row") || tag == QLatin1String("column")) {
                const bool inFlex = n->parent && (n->parent->tag == QLatin1String("row") || n->parent->tag == QLatin1String("column"));
                m_usage.tags.insert(QStringLiteral("flex"));
                L(QStringLiteral("%1 = mui_flex_create(%2, %3);").arg(v, parent, tag == QLatin1String("row") ? "MUI_FLEX_ROW" : "MUI_FLEX_COLUMN"));
                L(QStringLiteral("if (!%1) return false;").arg(v));
                L(QStringLiteral("mui_flex_set_gap(%1, (uint8_t)%2);").arg(v).arg(attrU8(n, QStringLiteral("gap"), 0)));
                L(QStringLiteral("mui_flex_set_padding(%1, (uint8_t)%2);").arg(v).arg(attrU8(n, QStringLiteral("padding"), 0)));
                static const QStringList justify = { "start", "center", "end", "between", "around" }, across = { "start", "center", "end", "stretch" };
                static const char *const justifyNames[] = { "MUI_FLEX_START", "MUI_FLEX_CENTER", "MUI_FLEX_END", "MUI_FLEX_SPACE_BETWEEN", "MUI_FLEX_SPACE_AROUND" };
                static const char *const alignNames[] = { "MUI_FLEX_ALIGN_START", "MUI_FLEX_ALIGN_CENTER", "MUI_FLEX_ALIGN_END", "MUI_FLEX_ALIGN_STRETCH" };
                if (justify.contains(n->attr(QStringLiteral("justify")))) L(QStringLiteral("mui_flex_set_justify(%1, %2);").arg(v, justifyNames[justify.indexOf(n->attr(QStringLiteral("justify")))]));
                if (across.contains(n->attr(QStringLiteral("align")))) L(QStringLiteral("mui_flex_set_align(%1, %2);").arg(v, alignNames[across.indexOf(n->attr(QStringLiteral("align")))]));
                if (parseBool(n, QStringLiteral("wrap"), false)) {
                    m_usage.flexWrap = true;
                    L(QStringLiteral("#if MUI_CFG_FLEX_WRAP"));
                    L(QStringLiteral("mui_flex_set_wrap(%1, true);").arg(v));
                    L(QStringLiteral("#endif"));
                }
                // A container in a flex container fits its content, unless the document gives it a size.
                const bool fit = inFlex && !n->has(QStringLiteral("w")) && !n->has(QStringLiteral("h"));
                if (parseBool(n, QStringLiteral("autosize"), fit)) {
                    m_usage.flexAutosize = true;
                    L(QStringLiteral("#if MUI_CFG_FLEX_AUTOSIZE"));
                    L(QStringLiteral("mui_flex_set_autosize(%1, true);").arg(v));
                    L(QStringLiteral("#endif"));
                }
            } else if (tag == QLatin1String("grid")) {
                m_usage.tags.insert(QStringLiteral("grid"));
                const QStringList rows = parseTracks(n->attr(QStringLiteral("rows"))), cols = parseTracks(n->attr(QStringLiteral("cols")));
                const QString rn = QStringLiteral("k_%1_rows%2").arg(sc.sid).arg(serial), cn = QStringLiteral("k_%1_cols%2").arg(sc.sid).arg(serial);
                sc.tables += QStringLiteral("static const int16_t %1[] = { %2 };\nstatic const int16_t %3[] = { %4 };\n").arg(rn, rows.join(QStringLiteral(", ")), cn, cols.join(QStringLiteral(", ")));
                L(QStringLiteral("%1 = mui_grid_create(%2, %3, %4, %5, %6);").arg(v, parent, rn).arg(rows.size()).arg(cn).arg(cols.size()));
                L(QStringLiteral("if (!%1) return false;").arg(v));
                L(QStringLiteral("mui_grid_set_gap(%1, (uint8_t)%2);").arg(v).arg(attrU8(n, QStringLiteral("gap"), 0)));
            } else if (tag == QLatin1String("tabview")) {
                L(QStringLiteral("%1 = mui_tabview_create(%2);").arg(v, parent));
            } else if (tag == QLatin1String("tab")) {
                if (!n->parent || n->parent->tag != QLatin1String("tabview")) { m_r.errors << QObject::tr("%1: A <tab> belongs inside a <tabview>.").arg(s.name); return; }
                L(QStringLiteral("%1 = mui_tabview_add(%2, %3);").arg(v, parent, cString(n->attr(QStringLiteral("title")))));
            } else if (tag == QLatin1String("dialog")) {
                if (!parseBool(n, QStringLiteral("open"), false)) {
                    m_r.warnings << QObject::tr("%1: The dialog “%2” is closed, and exported code can't open it, so it isn't exported.").arg(s.name, n->attr(QStringLiteral("id")));
                    return;
                }
                const QStringList names = (n->has(QStringLiteral("buttons")) && !n->attr(QStringLiteral("buttons")).isEmpty() ? n->attr(QStringLiteral("buttons")) : QStringLiteral("OK")).split(QLatin1Char(','));
                if (names.size() > 6) { m_r.errors << QObject::tr("%1: A dialog has at most 6 buttons.").arg(s.name); return; }
                QStringList quoted;
                for (const QString &b : names) quoted << cString(b);
                m_usage.tags.insert(QStringLiteral("label"));
                m_usage.tags.insert(QStringLiteral("button"));
                L(QStringLiteral("{"));
                L(QStringLiteral("    static const char *const names[] = { %1 };").arg(quoted.join(QStringLiteral(", "))));
                L(QStringLiteral("    %1 = mui_dialog_create(%2, %3, names, %4);").arg(v, cString(n->attr(QStringLiteral("title"))), cString(n->attr(QStringLiteral("message")))).arg(names.size()));
                L(QStringLiteral("}"));
                const QString pop = QStringLiteral("pop_%1_%2").arg(sc.sid).arg(serial);
                sc.globals << QStringLiteral("static mui_obj_t *%1;").arg(pop);
                sc.popups << pop;
                L(QStringLiteral("%1 = %2;").arg(pop, v));
            } else {
                m_r.errors << QObject::tr("%1: <%2> isn't supported in exported C code.").arg(s.name, tag);
                return;
            }
            if (!isRoot && tag != QLatin1String("label") && tag != QLatin1String("checkbox") && tag != QLatin1String("toggle") && tag != QLatin1String("slider") &&
                tag != QLatin1String("progress") && tag != QLatin1String("textfield"))
                L(QStringLiteral("if (!%1) return false;").arg(v));

            // The common attributes, in the order that the runtime applies them.
            const QString pw = QStringLiteral("mui_obj_screen_rect(%1).w").arg(parent), ph = QStringLiteral("mui_obj_screen_rect(%1).h").arg(parent);
            const QString x = dim(n->attr(QStringLiteral("x")), pw, QStringLiteral("%1->rect.x").arg(v));
            const QString y = dim(n->attr(QStringLiteral("y")), ph, QStringLiteral("%1->rect.y").arg(v));
            const QString w = dim(n->attr(QStringLiteral("w")), pw, QStringLiteral("mui_obj_screen_rect(%1).w").arg(v));
            const QString h = dim(n->attr(QStringLiteral("h")), ph, QStringLiteral("mui_obj_screen_rect(%1).h").arg(v));
            if (tag != QLatin1String("dialog") && tag != QLatin1String("tooltip")) {      // the library places these
                L(QStringLiteral("mui_obj_set_pos(%1, (int16_t)(%2), (int16_t)(%3));").arg(v, x, y));
                L(QStringLiteral("mui_obj_set_size(%1, (int16_t)(%2), (int16_t)(%3));").arg(v, w, h));
            }
            if (parseBool(n, QStringLiteral("hidden"), false)) L(QStringLiteral("mui_obj_set_hidden(%1, true);").arg(v));
            if (parseBool(n, QStringLiteral("disabled"), false)) L(QStringLiteral("mui_obj_set_enabled(%1, false);").arg(v));
            const QString touch = n->attr(QStringLiteral("touch"));
            if (touch == QLatin1String("block") || touch == QLatin1String("pass")) {
                L(QStringLiteral("#if MUI_CFG_TOUCH_THROUGH"));
                L(QStringLiteral("mui_obj_set_touch(%1, %2);").arg(v, touch == QLatin1String("pass") ? "MUI_TOUCH_PASS" : "MUI_TOUCH_BLOCK"));
                L(QStringLiteral("#endif"));
            }
            if (n->has(QStringLiteral("opacity"))) {
                int o = 0;
                const QString a = n->attr(QStringLiteral("opacity"));
                bool ok;
                if (a.endsWith(QLatin1Char('%'))) { ok = parseInt(a.chopped(1), &o); o = 255 * o / 100; } else ok = parseInt(a, &o);
                if (ok) {
                    m_usage.opacity = true;
                    L(QStringLiteral("#if MUI_CFG_OPACITY"));
                    L(QStringLiteral("mui_obj_set_opacity(%1, %2);").arg(v).arg(qBound(0, o, 255)));
                    L(QStringLiteral("#endif"));
                }
            }
            if (n->has(QStringLiteral("font"))) {
                const QString f = fontRef(n->attr(QStringLiteral("font")));
                if (!f.isEmpty()) L(QStringLiteral("mui_obj_set_font(%1, %2);").arg(v, f));
            }

            // the id
            const QString id = n->attr(QStringLiteral("id"));
            if (!id.isEmpty()) {
                if (seen.contains(id)) { m_r.errors << QObject::tr("%1: The id “%2” is used twice.").arg(s.name, id); return; }
                seen.insert(id);
                const QString sym = QStringLiteral("ui_%1_%2").arg(sc.idSid, ident(id));
                if (!sc.publicIds.contains(sym)) {
                    sc.publicIds << sym;
                    sc.globals << QStringLiteral("mui_obj_t *%1;").arg(sym);
                    sc.ids << id;
                }
                L(QStringLiteral("%1 = %2;").arg(sym, v));
                sc.idAssigned << sym;
            }

            // handlers
            static const char *const attrs[3] = { "onclick", "onchange", "onsubmit" };
            QString names[3];
            bool anyHandler = false;
            for (int i = 0; i < 3; ++i) {
                names[i] = n->attr(QLatin1String(attrs[i]));
                anyHandler = anyHandler || !names[i].isEmpty();
            }
            // A dialog sends its answer as a click, and names its handler `onchoice`.
            if (tag == QLatin1String("dialog") && names[0].isEmpty()) {
                names[0] = n->attr(QStringLiteral("onchoice"));
                anyHandler = anyHandler || !names[0].isEmpty();
            }
            // `goto="screen"` and `back` are a click handler that needs no script, as in the runtime.
            if (names[0].isEmpty()) {
                const QString go = n->attr(QStringLiteral("goto"));
                if (!go.isEmpty()) {
                    bool found = false;
                    for (const auto &other : m_screens) found = found || other->name == go;
                    if (!found) { m_r.errors << QObject::tr("%1: goto=“%2” names no screen.").arg(s.name, go); return; }
                    names[0] = QStringLiteral("@goto:") + go;
                    anyHandler = true;
                    m_usage.nav = true;
                } else if (n->has(QStringLiteral("back"))) {
                    names[0] = QStringLiteral("@back");
                    anyHandler = true;
                    m_usage.nav = true;
                }
            }
            if (tag == QLatin1String("dialog")) anyHandler = true;       // it always clears its pointers when it closes
            if (anyHandler) {
                QString scripts, hooks;
                const QHash<QString, bool> typed = m_typedFunctions.value(s.name);
                for (int i = 0; i < 3; ++i) {
                    const QString &hn = names[i];
                    const bool isNav = hn.startsWith(QLatin1Char('@'));
                    const bool isScript = !hn.isEmpty() && (isNav || typed.contains(hn));
                    if (isScript && !isNav && typed.contains(hn) && !typed.value(hn)) {
                        m_r.errors << QObject::tr("%1: The handler “%2” takes parameters that an event can't give. A handler takes nothing, or the element.").arg(s.name, hn);
                        return;
                    }
                    scripts += (isScript ? cString(hn) : QStringLiteral("0")) + (i < 2 ? ", " : "");
                    if (!hn.isEmpty() && !isScript) {
                        static const QRegularExpression ok(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
                        if (!ok.match(hn).hasMatch()) { m_r.errors << QObject::tr("%1: “%2” can't be a C function name.").arg(s.name, hn); return; }
                        if (!m_hooks.contains(hn)) m_hooks << hn;
                        hooks += QStringLiteral("ui_on_%1").arg(hn);
                    } else {
                        hooks += QStringLiteral("0");
                    }
                    if (i < 2) hooks += QStringLiteral(", ");
                }
                const QString table = QStringLiteral("k_%1_h%2").arg(sc.sid).arg(serial);
                sc.tables += QStringLiteral("static const ui_handlers_t %1 = { %2, { %3 }, { %4 } };\n")
                                 .arg(table, id.isEmpty() ? QStringLiteral("\"\"") : cString(id), scripts, hooks);
                if (tag == QLatin1String("dialog")) {
                    const QString wrap = QStringLiteral("k_%1_d%2").arg(sc.sid).arg(serial);
                    const QString idPtr = id.isEmpty() ? QStringLiteral("NULL") : QStringLiteral("&ui_%1_%2").arg(sc.idSid, ident(id));
                    sc.tables += QStringLiteral("static const ui_dialog_t %1 = { &%2, %3, &pop_%4_%5 };\n").arg(wrap, table, idPtr, sc.sid).arg(serial);
                    L(QStringLiteral("mui_obj_set_callback(%1, ui_dialog_dispatch, (void *)&%2);").arg(v, wrap));
                } else {
                    L(QStringLiteral("mui_obj_set_callback(%1, ui_dispatch, (void *)&%2);").arg(v, table));
                }
            }

            // A child of a row or a column: grow, margin, and its own alignment.
            const QString parentTag = n->parent ? n->parent->tag : QString();
            if ((parentTag == QLatin1String("row") || parentTag == QLatin1String("column")) &&
                (n->has(QStringLiteral("grow")) || n->has(QStringLiteral("margin")) || n->has(QStringLiteral("self")))) {
                static const QStringList selfNames = { "start", "center", "end", "stretch" };
                const int self = selfNames.indexOf(n->attr(QStringLiteral("self")));
                L(QStringLiteral("mui_flex_item(%1, (uint8_t)%2, (uint8_t)%3, %4);").arg(v).arg(attrU8(n, QStringLiteral("grow"), 0)).arg(attrU8(n, QStringLiteral("margin"), 0)).arg(self < 0 ? QStringLiteral("MUI_FLEX_SELF_AUTO") : QString::number(self)));
            }
            // A child of a grid: its cell, its span, and how it sits in them.
            if (parentTag == QLatin1String("grid") && (n->has(QStringLiteral("row")) || n->has(QStringLiteral("col")))) {
                static const char *const cellNames[] = { "MUI_ALIGN_FILL", "MUI_ALIGN_CENTER", "MUI_ALIGN_LEFT", "MUI_ALIGN_RIGHT", "MUI_ALIGN_TOP", "MUI_ALIGN_BOTTOM",
                                                         "MUI_ALIGN_TOP_LEFT", "MUI_ALIGN_TOP_RIGHT", "MUI_ALIGN_BOTTOM_LEFT", "MUI_ALIGN_BOTTOM_RIGHT" };
                static const QStringList cells = { "fill", "center", "left", "right", "top", "bottom", "top-left", "top-right", "bottom-left", "bottom-right" };
                const int cell = cells.indexOf(n->attr(QStringLiteral("cell")));
                L(QStringLiteral("mui_grid_place_span(%1, (uint8_t)%2, (uint8_t)%3, (uint8_t)%4, (uint8_t)%5, %6);").arg(v)
                      .arg(attrU8(n, QStringLiteral("row"), 0)).arg(attrU8(n, QStringLiteral("col"), 0)).arg(attrRange(n, QStringLiteral("row-span"), 1, 1, 255))
                      .arg(attrRange(n, QStringLiteral("col-span"), 1, 1, 255)).arg(cellNames[cell < 0 ? 0 : cell]));
            }

            // Style attributes, as the runtime applies them.
            static const char *const styleKeys[] = { "bg", "color", "radius", "border", "border-color", "shadow" };
            // A panel with `bg="none"` draws no box. The switch MUI_CFG_PANEL_NONE turns that on in the core, and config.h sets it when a
            // screen uses it. With the switch off, the call is not compiled, as the runtime ignores the value.
            const bool noBox = n->isGroup();
            if (noBox) {
                m_usage.panelNone = true;
                L(QStringLiteral("#if MUI_CFG_PANEL_NONE"));
                L(QStringLiteral("mui_panel_set_box(%1, false);").arg(v));
                L(QStringLiteral("#endif"));
            }
            bool anyStyle = false;
            for (const char *k : styleKeys) anyStyle = anyStyle || (n->has(QLatin1String(k)) && !(noBox && QLatin1String(k) == QLatin1String("bg")));
            if (anyStyle) {
                m_usage.style = true;
                const QString st = QStringLiteral("st_%1_%2").arg(sc.sid).arg(serial);
                sc.globals << QStringLiteral("static mui_style_t %1;").arg(st);
                L(QStringLiteral("#if MUI_CFG_OBJ_STYLE"));
                L(QStringLiteral("%1 = *mui_obj_style(%2);").arg(st, v));
                quint32 col;
                if (n->has(QStringLiteral("bg")) && parseColor(n->attr(QStringLiteral("bg")), &col)) {
                    // A style passes down to the children, and `accent` is the fill of buttons, sliders, and toggles. So a
                    // panel keeps its color for itself, as the runtime does, and a button in it keeps its own fill and label.
                    if (tag == QLatin1String("panel")) L(QStringLiteral("mui_panel_set_color(%1, %2);").arg(v, hex(col)));
                    else L(QStringLiteral("%1.accent = %1.accent_hover = %2;").arg(st, hex(col)));
                }
                if (n->has(QStringLiteral("color")) && parseColor(n->attr(QStringLiteral("color")), &col)) {
                    L(QStringLiteral("%1.text = %2;").arg(st, hex(col)));
                    if (tag == QLatin1String("button")) L(QStringLiteral("%1.surface = %2;").arg(st, hex(col)));
                }
                if (n->has(QStringLiteral("radius"))) L(QStringLiteral("%1.radius = (uint8_t)%2;").arg(st).arg(attrU8(n, QStringLiteral("radius"), 0)));
                {   // The runtime always recomputes the border color, so an inherited border follows the text color.
                    m_usage.border = true;
                    L(QStringLiteral("#if MUI_CFG_BORDER"));
                    if (n->has(QStringLiteral("border"))) L(QStringLiteral("%1.border = (uint8_t)%2;").arg(st).arg(attrU8(n, QStringLiteral("border"), 0)));
                    const bool bc = n->has(QStringLiteral("border-color")) && parseColor(n->attr(QStringLiteral("border-color")), &col);
                    L(QStringLiteral("%1.border_color = %2;").arg(st, bc ? hex(col) : QStringLiteral("(%1.border ? %1.text : 0)").arg(st)));
                    L(QStringLiteral("#endif"));
                }
                if (n->has(QStringLiteral("shadow"))) {
                    m_usage.shadow = true;
                    L(QStringLiteral("#if MUI_CFG_SHADOW"));
                    L(QStringLiteral("%1.shadow = (uint8_t)%2; %1.shadow_dy = 2; %1.shadow_alpha = 90; %1.shadow_color = 0;").arg(st).arg(attrU8(n, QStringLiteral("shadow"), 0)));
                    L(QStringLiteral("#endif"));
                }
                L(QStringLiteral("mui_obj_set_style(%1, &%2);").arg(v, st));
                L(QStringLiteral("#endif"));
            }

            // Text content arrives when the element closes, after its style, so it fits with the final font.
            if (fitText) {
                const bool isButton = tag == QLatin1String("button");
                const QString text = cString(n->text.trimmed());
                L(QStringLiteral("%1(%2, %3);").arg(isButton ? "mui_button_set_text" : "mui_label_set_text", v, text));
                L(QStringLiteral("ui_fit(%1, %2, %3, %4, %5, %6);").arg(v).arg(n->has(QStringLiteral("w")) ? 1 : 0)
                      .arg(n->has(QStringLiteral("h")) ? 1 : 0).arg(isButton ? 16 : 0).arg(isButton ? 8 : 0).arg(text));
            }

            // The runtime ignores unknown attributes too. Say so.
            static const QSet<QString> known = { "id", "x", "y", "w", "h", "hidden", "disabled", "opacity", "font", "bg", "color", "radius",
                "border", "border-color", "shadow", "onclick", "onchange", "onsubmit", "text", "align", "wrap", "checked", "on", "min",
                "max", "value", "capacity", "src", "selected", "title", "message", "buttons", "open", "onchoice", "goto", "back",
                "touch", "for", "delay", "total", "page", "values", "colors", "type", "points", "grid", "items", "group", "width", "readonly", "period", "gap", "padding", "justify", "autosize", "rows", "cols", "grow", "margin", "self", "row", "col", "row-span", "col-span", "cell" };
            for (const Attr &a : n->attrs)
                if (!known.contains(a.name)) m_r.warnings << QObject::tr("%1: <%2> has an attribute “%3” that the exported code ignores.").arg(s.name, tag, a.name);

            for (const Node *ch : n->children)
                if (ch->isElement() && ch->tag != QLatin1String("script")) visit(ch, v);
            if (tag == QLatin1String("tabview") && attrInt(n, QStringLiteral("selected"), 0) > 0)
                L(QStringLiteral("mui_tabview_select(%1, %2);").arg(v).arg(attrInt(n, QStringLiteral("selected"), 0)));
        };

        for (const Node *r : roots) {
            if (rootVars) *rootVars << QStringLiteral("o%1").arg(counter + 1);
            visit(r, parentExpr);
        }
        sc.count = counter;
    }

    // One C function for each template in the screen's script. It builds the elements under `parent`,
    // and when something fails, it deletes what it built and puts back the id pointers that it changed.
    // The function that builds a copy of a template under `parent`, and the one that the scripts call to add it.
    void buildCopy(Screen &s)
    {
        const QString name = Project::templateName(s.name);
        m_cur = name;
        const Node *element = nullptr;
        int elements = 0;
        for (const Node *c : s.doc.root()->children)
            if (c->isElement() && c->tag != QLatin1String("script") && c->tag != QLatin1String("style")) { element = c; ++elements; }
        if (elements != 1) {
            m_r.errors << QObject::tr("The template “%1” needs exactly one top element, such as a panel that holds the others.").arg(name);
            return;
        }
        static const char *const itemAttrs[] = { "grow", "margin", "self", "row", "col", "row-span", "col-span", "cell" };
        for (const char *a : itemAttrs)
            if (element->has(QLatin1String(a))) {
                m_r.errors << QObject::tr("The template “%1” has “%2” on its top element. The export doesn't know the parent, so put it on an element inside.").arg(name, QLatin1String(a));
                return;
            }
        ScreenCode tc;
        tc.name = name;
        tc.sid = QStringLiteral("tpl_%1").arg(ident(name));
        tc.idSid = tc.sid;
        tc.fragment = true;
        QStringList rootVars;
        buildTree(s, tc, { element }, QStringLiteral("parent"), &rootVars);
        if (!m_r.errors.isEmpty()) return;

        QString f = QStringLiteral("/* ---- template \"%1\" */\n\n").arg(name);
        for (const QString &g : tc.globals) f += (g.startsWith(QLatin1String("static")) ? QString() : QStringLiteral("static ")) + g + QLatin1Char('\n');
        f += QLatin1Char('\n') + tc.tables + QStringLiteral("\nstatic bool ui_%1_build(mui_obj_t *parent, mui_obj_t **root)\n{\n").arg(tc.sid);
        QStringList vars;
        for (int i = 1; i <= tc.count; ++i) vars << QStringLiteral("*o%1 = NULL").arg(i);
        QString body = tc.body;
        body.replace(QStringLiteral("return false;"), QStringLiteral("goto fail;"));
        f += QStringLiteral("    mui_obj_t %1;\n").arg(vars.join(QStringLiteral(", "))) + body +
             QStringLiteral("    *root = o1;\n    return true;\n");
        if (body.contains(QStringLiteral("goto fail;"))) f += QStringLiteral("fail:\n    if (o1) mui_obj_delete(o1);\n    return false;\n");
        f += QStringLiteral("}\n\n") + tc.after;
        QStringList names, parts;
        for (int i = 0; i < tc.ids.size(); ++i) {
            names << cString(tc.ids[i]);
            parts << tc.publicIds[i];
        }
        m_maxParts = qMax(m_maxParts, int(parts.size()));
        f += QStringLiteral("static const char *const k_%1_parts[] = { %2 };\n\n").arg(tc.sid, (names + QStringList{ QStringLiteral("NULL") }).join(QStringLiteral(", ")));
        m_copyCode += f;
        m_addCases += QStringLiteral("    if (!strcmp(name, %1)) return ui_%2_add(parent);\n").arg(cString(name), tc.sid);
        f = QStringLiteral("static mui_obj_t *ui_%1_add(mui_obj_t *parent)\n{\n    mui_obj_t *root = NULL;\n    ui_copy_t *c = ui_copy_slot();\n"
                           "    if (!c || !ui_%1_build(parent, &root)) return NULL;\n    memset(c, 0, sizeof *c);\n    c->root = root;\n    c->names = k_%1_parts;\n").arg(tc.sid);
        for (int i = 0; i < parts.size(); ++i) f += QStringLiteral("    c->parts[%1] = %2;\n").arg(i).arg(parts[i]);
        m_copyCode += f + QStringLiteral("    c->number = g_number = g_number % 4095 + 1;\n    mui_obj_invalidate(parent);\n    return root;\n}\n\n");
        if (!m_muis) return;
        QString add = QStringLiteral("int muis_add_%1(const char *parent_id)\n{\n    mui_obj_t *parent = parent_id[0] ? ui_element(parent_id) : *g_current->root, *root = parent ? ui_add(parent, \"%1\") : NULL;\n"
                                     "    return root ? ui_copy_around(root)->number : 0;\n}\n\n").arg(name, tc.sid);
        m_addCode += add;
    }

    // The table of the copies, which finds their parts.
    QString copyTable() const
    {
        const QString idCode = QStringLiteral(
            "static mui_obj_t *ui_copy_element(const char *id)\n{\n    int number = 0;\n    const char *p = id + 1;\n"
            "    while (*p >= '0' && *p <= '9') number = number * 10 + (*p++ - '0');\n"
            "    for (int i = 0; i < UI_COPIES; i++) {\n        const ui_copy_t *c = &g_copies[i];\n"
            "        if (c->number != number || !c->root || !mui_obj_valid(c->root)) continue;\n        if (!*p) return c->root;\n"
            "        for (int k = 0; *p == '.' && c->names[k]; k++)\n            if (!strcmp(c->names[k], p + 1)) return c->parts[k] && mui_obj_valid(c->parts[k]) ? c->parts[k] : NULL;\n"
            "    }\n    return NULL;\n}\n\n"
            "/* The id of `o` if a copy holds it: `part` is the name that the template gives it. Else `part`. */\n"
            "static const char *ui_copy_id(const mui_obj_t *o, const char *part, char id[32])\n{\n"
            "    const ui_copy_t *c = ui_copy_around(o);\n    if (!c) return part;\n    char digits[5];\n    int n = 0, d = 0, number = c->number;\n"
            "    do digits[d++] = (char)('0' + number % 10); while ((number /= 10) != 0);\n    id[n++] = '#';\n    while (d) id[n++] = digits[--d];\n"
            "    if (o != c->root && part[0]) {\n        id[n++] = '.';\n        while (*part && n < 31) id[n++] = *part++;\n    }\n    id[n] = 0;\n    return id;\n}\n\n");
        return QStringLiteral(
            "/* ---- the copies of templates */\n\n#ifndef UI_COPIES\n#define UI_COPIES 32            /* Copies on a screen at one time. */\n#endif\n\n"
            "typedef struct { mui_obj_t *root; int number; const char *const *names; mui_obj_t *parts[%1]; } ui_copy_t;\n"
            "static ui_copy_t g_copies[UI_COPIES];\nstatic int g_number;\n\n"
            "static ui_copy_t *ui_copy_slot(void)\n{\n    for (int i = 0; i < UI_COPIES; i++)\n        if (!g_copies[i].root || !mui_obj_valid(g_copies[i].root)) return &g_copies[i];\n    return NULL;\n}\n\n"
            "/* The copy that `o` is in, or is */\nstatic const ui_copy_t *ui_copy_around(const mui_obj_t *o)\n{\n"
            "    for (; o; o = o->parent)\n        for (int i = 0; i < UI_COPIES; i++)\n            if (g_copies[i].root == o) return &g_copies[i];\n    return NULL;\n}\n\n"
            "%2"
            "/* Forgets the copies and parts that are about to go: `gone`, unless `keep`, and all that it holds. */\n"
            "static void ui_copy_forget_one(mui_obj_t **p, const mui_obj_t *gone, bool keep)\n{\n"
            "    if (!*p || !mui_obj_valid(*p)) return;\n    for (const mui_obj_t *o = keep ? (*p)->parent : *p; o; o = o->parent)\n        if (o == gone) { *p = NULL; return; }\n}\n\n"
            "static void ui_copy_forget(const mui_obj_t *gone, bool keep)\n{\n    for (int i = 0; i < UI_COPIES; i++) {\n"
            "        for (int k = 0; k < %1; k++) ui_copy_forget_one(&g_copies[i].parts[k], gone, keep);\n"
            "        ui_copy_forget_one(&g_copies[i].root, gone, keep);\n    }\n}\n\n"
            "mui_obj_t *ui_copy_of(mui_obj_t *o)\n{\n    const ui_copy_t *c = ui_copy_around(o);\n    return c ? c->root : NULL;\n}\n\n"
            "mui_obj_t *ui_part(mui_obj_t *copy, const char *name)\n{\n    const ui_copy_t *c = ui_copy_around(copy);\n    if (!c || c->root != copy || !name) return NULL;\n"
            "    for (int k = 0; c->names[k]; k++)\n        if (!strcmp(c->names[k], name)) return c->parts[k] && mui_obj_valid(c->parts[k]) ? c->parts[k] : NULL;\n    return NULL;\n}\n\n")
            .arg(qMax(1, m_maxParts)).arg(m_muis ? idCode : QString());
    }

    // ---- the files

    QString assetInit(const Resource &r) const
    {
        for (const PlacedAsset &a : m_assets) {
            if (a.name.compare(r.name, Qt::CaseInsensitive) != 0) continue;
            const MemoryRegion *m = m_p.memory(a.memory);
            const QString macro = r.kind == Resource::Kind::Font ? QStringLiteral("MUI_FONT") : QStringLiteral("MUI_IMAGE");
            const QString addr = QString::asprintf("0x%08Xu", a.address);
            if (m && m->kind == MemoryRegion::Kind::Mapped) return QStringLiteral("%1_MEM((const uint8_t *)%2)").arg(macro, addr);
            return QStringLiteral("%1_EXT(%2)").arg(macro, addr);
        }
        return {};
    }

    // The data assets, each followed by its CRC, and the table that the scripts find them in. One in memory that the CPU
    // can address is a const array, and one in external memory is where the .bin has it.
    bool writeData(QString &h, QString &c)
    {
        QString table;
        int count = 0;
        for (const Resource &r : m_p.resources) {
            if (r.kind != Resource::Kind::Data) continue;
            const MemoryRegion *m = m_p.memory(r.memory);
            if (m && m->kind == MemoryRegion::Kind::External) {
                const PlacedAsset *placed = nullptr;
                for (const PlacedAsset &a : m_assets)
                    if (a.name.compare(r.name, Qt::CaseInsensitive) == 0) placed = &a;
                if (!placed) {
                    m_r.errors << QObject::tr("The resource “%1” has no place in memory. Give it a memory in its properties.").arg(r.name);
                    return false;
                }
                const QString upper = QStringLiteral("UI_DATA_%1").arg(ident(r.name).toUpper());
                const QString address = QString::asprintf("0x%08Xu", placed->address);
                const quint32 size = placed->size - 4;
                h += QStringLiteral("\n/* In %1. The CRC-32 of the bytes follows them. */\n#define %2_ADDR %3\n#define %2_SIZE %4u\n")
                         .arg(r.memory, upper, address).arg(size);
                table += QStringLiteral("    { \"%1\", MUI_ASSET_EXT(%2), %3u },\n").arg(r.name, address).arg(size);
                ++count;
                continue;
            }
            QFile f(m_p.resolve(r.source));
            if (!f.open(QIODevice::ReadOnly)) {
                m_r.errors << QObject::tr("Could not read %1.").arg(r.source);
                return false;
            }
            QByteArray data = f.readAll();
            const qsizetype size = data.size();
            const quint32 crc = mui_bundle_data_crc(data.constData(), uint32_t(size));
            for (int i = 0; i < 4; ++i) data.append(char(crc >> (8 * i)));
            const QString sym = QStringLiteral("ui_data_%1").arg(ident(r.name)), upper = sym.toUpper();
            const QString section = QStringLiteral("UI_DATA_%1_SECTION").arg(ident(r.name).toUpper());
            h += QStringLiteral("\n#define %1_SIZE %2u              /* the CRC-32 of the bytes follows them */\nextern const uint8_t %3[%4];\n")
                     .arg(upper).arg(size).arg(sym).arg(data.size());
            c += QStringLiteral("\n#ifndef %1\n#define %1\n#endif\n%1 const uint8_t %2[%3] = {").arg(section, sym).arg(data.size());
            for (qsizetype i = 0; i < data.size(); ++i) {
                if (i % 16 == 0) c += QStringLiteral("\n   ");
                c += QStringLiteral(" 0x%1,").arg(quint8(data[i]), 2, 16, QLatin1Char('0'));
            }
            c += QStringLiteral("\n};\n");
            table += QStringLiteral("    { \"%1\", MUI_ASSET_MEM(%2), %3u },\n").arg(r.name, sym).arg(size);
            ++count;
        }
        if (!m_muisHeader.contains(QLatin1String("muis_asset_find"))) return true;
        if (!count) table = QStringLiteral("    { \"\", MUI_ASSET_MEM(0), 0u },\n");
        c.replace(QStringLiteral("#include \"ui_assets.h\"\n"), QStringLiteral("#include \"ui_assets.h\"\n#include \"muis_scripts.h\"\n\n#include <string.h>\n"));
        c += QStringLiteral("\n/* What the scripts read with asset(). A handle is the place in the table, from 1. */\n"
                            "static const struct { const char *name; mui_asset_t asset; uint32_t size; } k_data[] = {\n%1};\n"
                            "#define UI_DATA_COUNT %2\n\n"
                            "int32_t muis_asset_find(const char *name)\n{\n    for (int32_t i = 0; i < UI_DATA_COUNT; i++)\n"
                            "        if (!strcmp(k_data[i].name, name)) return i + 1;\n    return 0;\n}\n\n"
                            "int32_t muis_asset_size(int32_t handle)\n{\n    return handle > 0 && handle <= UI_DATA_COUNT ? (int32_t)k_data[handle - 1].size : -1;\n}\n\n"
                            "bool muis_asset_read(int32_t handle, uint32_t offset, void *data, uint32_t len)\n{\n"
                            "    if (handle <= 0 || handle > UI_DATA_COUNT) return false;\n"
                            "    mui_asset_read(&k_data[handle - 1].asset, offset, data, len);\n    return true;\n}\n")
                 .arg(table).arg(count);
        return true;
    }

    bool writeAll()
    {
        const QString dir = m_r.outputDir;
        auto put = [&](const QString &name, const QString &text) {
            if (!writeText(QDir(dir).filePath(name), text)) { m_r.errors << QObject::tr("Can't write %1.").arg(name); return false; }
            m_r.files << name;
            return true;
        };

        QString assetsC = QStringLiteral("/* Generated by mUI Studio. Do not edit. */\n#include \"ui_assets.h\"\n\n");
        QString assetsH = QStringLiteral("/* Generated by mUI Studio. Do not edit. The resources that the screens use. */\n#ifndef UI_ASSETS_H\n#define UI_ASSETS_H\n\n#include \"mui/mui.h\"\n\n");
        for (const Resource &r : m_p.resources) {
            if (r.kind == Resource::Kind::Data) continue;
            const bool font = r.kind == Resource::Kind::Font;
            const QString sym = QStringLiteral("ui_%1_%2").arg(font ? "font" : "image", ident(r.name));
            const QString type = font ? QStringLiteral("mui_font_t") : QStringLiteral("mui_image_t");
            const QString init = assetInit(r);
            if (init.isEmpty()) {
                if (m_usedRes.contains(r.name)) m_r.errors << QObject::tr("The resource “%1” has no place in memory. Give it a memory in its properties.").arg(r.name);
                continue;
            }
            assetsH += QStringLiteral("extern const %1 %2;\n").arg(type, sym);
            assetsC += QStringLiteral("const %1 %2 = %3;\n").arg(type, sym, init);
        }
        if (!writeData(assetsH, assetsC)) return false;
        assetsH += QStringLiteral("\n#endif\n");
        if (!m_r.errors.isEmpty()) return false;
        if (!put(QStringLiteral("ui_assets.h"), assetsH) || !put(QStringLiteral("ui_assets.c"), assetsC)) return false;
        if (!m_assetsHeader.isEmpty()) {
            const QString target = QDir(dir).filePath(QStringLiteral("assets.h"));
            QFile::remove(target);
            if (QFile::copy(m_assetsHeader, target)) m_r.files << QStringLiteral("assets.h");
        }

        if (m_muis && (!put(QStringLiteral("muis_scripts.h"), m_muisHeader) || !put(QStringLiteral("muis_scripts.c"), m_muisSource))) return false;

        if (!put(QStringLiteral("config.h"), configH()) || !put(QStringLiteral("ui.h"), uiH()) || !put(QStringLiteral("ui.c"), uiC()) ||
            !put(QStringLiteral("ui_hooks.h"), hooksH()) || !put(QStringLiteral("ui_port.h"), portH()) || !put(QStringLiteral("README.txt"), readme()))
            return false;
        // The port is the application's after the first export, so it is never overwritten.
        if (!QFile::exists(QDir(dir).filePath(QStringLiteral("ui_port.c")))) {
            if (!put(QStringLiteral("ui_port.c"), portCText())) return false;
        }
        m_r.hooks = m_hooks;
        return true;
    }

    QString fmtMacro() const
    {
        const QString f = m_p.display.format;
        if (f == QLatin1String("mono1")) return QStringLiteral("MUI_FMT_MONO1");
        if (f == QLatin1String("gray4")) return QStringLiteral("MUI_FMT_GRAY4");
        if (f == QLatin1String("gray8")) return QStringLiteral("MUI_FMT_GRAY8");
        if (f == QLatin1String("rgb888")) return QStringLiteral("MUI_FMT_RGB888");
        if (f == QLatin1String("argb8888")) return QStringLiteral("MUI_FMT_ARGB8888");
        return QStringLiteral("MUI_FMT_RGB565");
    }

    bool hasExternal() const
    {
        for (const MemoryRegion &m : m_p.memories)
            if (m.kind == MemoryRegion::Kind::External) return true;
        return false;
    }

    QString configH() const
    {
        const PoolEstimate est = Pool::estimate(m_p);
        static const QStringList widgets = { "label", "button", "image", "panel", "separator", "progress", "slider", "toggle", "checkbox", "textfield", "tabview", "dialog", "keyboard", "grid", "flex", "listbox", "scrollview",
                                             "radio", "combobox", "textarea", "arc", "spinner", "roller", "scrollbar", "tooltip", "chart" };
        QString c;
        c += QStringLiteral("/* Generated by mUI Studio from the project's settings and from what its screens use.\n"
                            " * Studio writes this file again on every export, so change the project and not this file. */\n"
                            "#ifndef UI_CONFIG_H\n#define UI_CONFIG_H\n\n");
        c += QStringLiteral("/* The display: %1 x %2, %3. */\n").arg(m_p.display.width).arg(m_p.display.height).arg(m_p.display.format);
        c += QStringLiteral("#define MUI_CFG_FORMAT %1\n").arg(fmtMacro());
        if (m_p.display.format == QLatin1String("rgb565")) c += QStringLiteral("#define MUI_CFG_RGB565_SWAP %1\n").arg(m_p.display.swapBytes ? 1 : 0);
        c += QStringLiteral("#define MUI_PROJECT_WIDTH %1\n#define MUI_PROJECT_HEIGHT %2\n").arg(m_p.display.width).arg(m_p.display.height);

        c += QStringLiteral("\n/* Where the memory of each feature comes from: 0 is a static block of the size below, and 1 is your allocator. The profile is %1. */\n").arg(m_p.target.memProfile);
        bool anyAlloc = false;
        for (const Targets::MemFeature &f : Targets::memFeatures()) {
            const bool alloc = Targets::memAlloc(m_p.target, f.key);
            const int set = Targets::memSizeSet(m_p.target, f.key);
            const int size = set > 0 ? set : (est.need(f.key, true) > 0 ? est.need(f.key, true) : f.defaultSize);
            if (f.key != QLatin1String("script")) anyAlloc = anyAlloc || alloc;
            c += QStringLiteral("#define %1 %2\n#define %1_SIZE %3\n").arg(f.macro).arg(alloc ? 1 : 0).arg(size);
        }
        c += anyAlloc ? QStringLiteral("#define MUI_CFG_STDLIB_ALLOC 1   /* a feature is allocated: malloc() and free(), until you call mui_set_allocator() */\n")
                      : QStringLiteral("#define MUI_CFG_STDLIB_ALLOC 0   /* every feature is static: no malloc() */\n");

        const QStringList target = Targets::describe(m_p);
        if (!target.isEmpty()) {
            c += QStringLiteral("\n/* The target of the project, which Studio keeps the screens inside:\n");
            for (const QString &line : target) c += QStringLiteral(" * %1\n").arg(line.trimmed());
            c += QStringLiteral(" */\n");
        }
        c += QStringLiteral("\n/* The widgets that the screens use. */\n");
        for (const QString &w : widgets) c += QStringLiteral("#define MUI_USE_%1 %2\n").arg(w.toUpper(), m_usage.tags.contains(w) ? "1" : "0");

        c += QStringLiteral("\n/* Drawing features. */\n");
        c += QStringLiteral("#define MUI_CFG_OBJ_STYLE %1\n#define MUI_CFG_BORDER %2\n#define MUI_CFG_SHADOW %3\n#define MUI_CFG_OPACITY %4\n#define MUI_CFG_GRADIENT 0\n")
                 .arg(m_usage.style ? 1 : 0).arg(m_usage.border ? 1 : 0).arg(m_usage.shadow ? 1 : 0).arg(m_usage.opacity ? 1 : 0);

        c += QStringLiteral("#define MUI_CFG_PANEL_NONE %1\n").arg(m_usage.panelNone ? 1 : 0);

        c += QStringLiteral("\n/* Layout features. */\n#define MUI_CFG_FLEX_WRAP %1\n#define MUI_CFG_FLEX_AUTOSIZE %2\n").arg(m_usage.flexWrap ? 1 : 0).arg(m_usage.flexAutosize ? 1 : 0);

        const bool anim = m_muisSource.contains(QStringLiteral("sys_(%1u,").arg(int(MUI_SC_SYS_ANIMATE)));    // a call of animate()
        c += QStringLiteral("\n/* Animation, which scripts turn on with animate(). */\n#define MUI_CFG_ANIM %1\n#define MUI_CFG_STATE_ANIM %1\n#define MUI_CFG_EASING_EXTRA %1\n").arg(anim ? 1 : 0);

        bool argb = false, pal = false, alpha = false, rle = false, kern = false;
        for (const Resource &r : m_p.resources) {
            if (r.kind == Resource::Kind::Font) { kern = kern || r.kerning; continue; }
            if (r.kind == Resource::Kind::Data) continue;
            argb = argb || r.imageType == QLatin1String("argb");
            pal = pal || r.imageType.startsWith(QLatin1Char('p'));
            alpha = alpha || r.imageType == QLatin1String("native-alpha");
            rle = rle || r.rle;
        }
        c += QStringLiteral("\n/* The image and font formats that the resources use. */\n");
        c += QStringLiteral("#define MUI_CFG_IMG_ARGB %1\n#define MUI_CFG_IMG_PALETTE %2\n#define MUI_CFG_IMG_ALPHA %3\n#define MUI_CFG_IMG_RLE %4\n")
                 .arg(argb ? 1 : 0).arg(pal ? 1 : 0).arg(alpha ? 1 : 0).arg(rle ? 1 : 0);
        c += QStringLiteral("#define MUI_CFG_IMG_SCALE 0\n#define MUI_CFG_IMG_NINE 0\n#define MUI_CFG_FONT_KERNING %1\n").arg(kern ? 1 : 0);

        c += QStringLiteral("\n/* Flick scrolling, and the bounce at the ends, for lists and scroll views. */\n#define MUI_CFG_KINETIC %1\n#define MUI_CFG_BOUNCE %1\n\n/* Input features that the screens don't use. */\n#define MUI_CFG_LONG_PRESS 0\n#define MUI_CFG_SWIPE 0\n#define MUI_CFG_MULTITOUCH 0\n").arg(Targets::switchAllowed(m_p.target, "MUI_CFG_KINETIC") ? 1 : 0);

        c += QStringLiteral("\n/* Scripts. */\n");
        c += m_muis ? QStringLiteral("/* The scripts are in muis_scripts.c. */\n") : QStringLiteral("/* The screens have no scripts. */\n");
        c += QStringLiteral("\n#endif\n");
        return c;
    }

    QString uiH() const
    {
        QString h;
        h += QStringLiteral("/* Generated by mUI Studio. Do not edit. */\n#ifndef UI_H\n#define UI_H\n\n#include \"mui/mui.h\"\n\n#ifdef __cplusplus\nextern \"C\" {\n#endif\n\n");
        h += QStringLiteral("/* Starts the library on your display and shows the first screen. Call it once,\n * after you set up the board. Returns false if something failed. */\nbool ui_init(const mui_display_t *display);\n\n");
        h += QStringLiteral("/* Shows a screen by name. Returns false if there is no such screen. */\nbool ui_show(const char *screen);\n\n");
        h += QStringLiteral("/* Call it from your main loop with the milliseconds since the last call. It runs\n * animation, script timers, and screen changes that scripts asked for. Then call\n * mui_refresh_step() or mui_refresh(). */\nvoid ui_tick(uint32_t ms);\n\n");
        if (m_muis || m_usage.nav)
            h += QStringLiteral("/* Asks ui_tick() to show a screen, or to go back when the name is empty. The goto and\n * back attributes, and scripts, call it. */\nvoid ui_navigate_request(const char *name);\n\n");
        if (!m_templates.empty())
            h += QStringLiteral("/* Adds a copy of a template as the last child of `parent`, or of the current screen\n * when `parent` is NULL, and returns it. It returns NULL when UI_COPIES copies are\n * on the screen already, or memory runs out. ui_part() returns the element of that name in a copy, and ui_copy_of() the copy\n * that an element is in. */\nmui_obj_t *ui_add(mui_obj_t *parent, const char *name);\n"
                                "mui_obj_t *ui_part(mui_obj_t *copy, const char *name);\nmui_obj_t *ui_copy_of(mui_obj_t *o);\n\n");
        h += QStringLiteral("/* The screens, in the order of the project. */\n");
        for (const ScreenCode &s : m_codes) h += QStringLiteral("#define UI_SCREEN_%1 \"%2\"\n").arg(s.sid.toUpper(), s.name);
        h += QStringLiteral("\n/* The elements that have an id. A pointer is NULL while its screen isn't shown. */\n");
        for (const ScreenCode &s : m_codes)
            for (const QString &g : s.globals)
                if (!g.startsWith(QLatin1String("static"))) h += QStringLiteral("extern %1\n").arg(g);
        h += QStringLiteral("\n#ifdef __cplusplus\n}\n#endif\n\n#endif\n");
        return h;
    }

    QString hooksH() const
    {
        QString h;
        h += QStringLiteral("/* Generated by mUI Studio. Do not edit.\n *\n * The functions that you write. */\n#ifndef UI_HOOKS_H\n#define UI_HOOKS_H\n\n#include \"mui/mui.h\"\n\n#ifdef __cplusplus\nextern \"C\" {\n#endif\n\n");
        h += QStringLiteral("/* Event handlers that a screen names and no script defines. The library calls each\n * one from mui_input_pointer() and the other input functions. */\n");
        for (const QString &n : m_hooks) h += QStringLiteral("void ui_on_%1(mui_obj_t *obj, mui_event_t event);\n").arg(n);
        if (m_hooks.isEmpty()) h += QStringLiteral("/* No handler needs your code. */\n");
        h += QStringLiteral("\n#ifdef __cplusplus\n}\n#endif\n\n#endif\n");
        return h;
    }

    QString portH() const
    {
        QString h;
        h += QStringLiteral("/* Generated by mUI Studio. Do not edit.\n *\n * The functions that only your board can provide. They are in ui_port.c, which Studio\n * writes once and never overwrites. */\n#ifndef UI_PORT_H\n#define UI_PORT_H\n\n#include \"mui/mui.h\"\n\n#ifdef __cplusplus\nextern \"C\" {\n#endif\n\n");
        h += QStringLiteral("/* Starts sending a band of pixels to the display and returns at once. When the\n * transfer ends, call mui_display_flush_done(), usually from the DMA interrupt. */\nvoid ui_port_flush(void *ctx, const mui_rect_t *area, const uint8_t *pixels, uint32_t len);\n\n");
        h += QStringLiteral("/* Called while the library waits. Put the CPU to sleep here, or leave it empty. */\nvoid ui_port_idle(void *ctx);\n\n");
        if (hasExternal())
            h += QStringLiteral("/* Starts reading `len` bytes at `addr` of external memory into `dst` and returns at\n * once. Then call mui_storage_read_done(). The addresses are the ones in assets.h. */\nvoid ui_port_read(void *ctx, uint32_t addr, void *dst, uint32_t len);\n\n");
        h += QStringLiteral("/* Fills in the display description for this project. */\nvoid ui_port_display(mui_display_t *display);\n");
        h += QStringLiteral("\n#ifdef __cplusplus\n}\n#endif\n\n#endif\n");
        return h;
    }

    QString portCText() const
    {
        QString c;
        c += QStringLiteral("/* The board side of the user interface. Fill in the bodies marked TODO.\n *\n * Studio wrote this file once. It never overwrites it, so your changes are safe. */\n#include \"ui_port.h\"\n\n#include \"config.h\"\n\n");
        c += QStringLiteral("/* TODO: send one band to the display. A band is `area->h` rows of `MUI_STRIDE(area->w)`\n * bytes. Set the display's window to `area` and start the transfer. */\n"
                            "void ui_port_flush(void *ctx, const mui_rect_t *area, const uint8_t *pixels, uint32_t len)\n{\n    (void)ctx; (void)area; (void)pixels; (void)len;\n"
                            "    /* lcd_set_window(area->x, area->y, area->w, area->h); */\n    /* spi_dma_start(pixels, len); */\n"
                            "    mui_display_flush_done();    /* Remove this line when the DMA interrupt calls it. */\n}\n\n");
        c += QStringLiteral("void ui_port_idle(void *ctx)\n{\n    (void)ctx;\n    /* __WFI(); */\n}\n\n");
        if (hasExternal())
            c += QStringLiteral("/* TODO: read from your external memory. */\nvoid ui_port_read(void *ctx, uint32_t addr, void *dst, uint32_t len)\n{\n    (void)ctx; (void)addr;\n"
                                "    /* qspi_read(addr, dst, len); */\n    for (uint32_t i = 0; i < len; i++) ((uint8_t *)dst)[i] = 0;\n    mui_storage_read_done();\n}\n\n");
        c += QStringLiteral("void ui_port_display(mui_display_t *d)\n{\n    d->width = MUI_PROJECT_WIDTH;\n    d->height = MUI_PROJECT_HEIGHT;\n    d->band_lines = 16;\n"
                            "    d->double_buffer = true;\n    d->flush = ui_port_flush;\n    d->idle = ui_port_idle;\n}\n");
        return c;
    }

    QString readme() const
    {
        QString r;
        r += QStringLiteral("Generated by mUI Studio.\n\nThis folder holds the user interface of the project as C code.\n\n"
                            "Build it\n  1. Compile the library: src/*.c and src/widgets/*.c, with the library's include/ folder on the include path.\n"
                            "  2. Add these files to your project: ui.c, ui_assets.c");
        if (m_muis) r += QStringLiteral(", muis_scripts.c");
        r += QStringLiteral(", and ui_port.c.\n  3. Compile everything with -DMUI_CONFIG_FILE=\\\"config.h\\\" and this folder on the include path.\n\n"
                            "Write\n  - ui_port.c: the display, and external memory if the project uses it. Studio never overwrites this file.\n");
        if (!m_hooks.isEmpty()) r += QStringLiteral("  - The functions in ui_hooks.h: handlers that your screens name.\n");
        if (m_muis)
            r += QStringLiteral("  - The functions at the end of muis_scripts.h that your scripts use: board_<name>(), muis_print(),\n"
                                "    muis_load(), and muis_save(). ui.c has muis_element_get() and muis_element_set().\n"
                                "  - To raise an event, call muis_call(\"name\", signature, args).\n");
        r += QStringLiteral("\nRun it\n  mui_display_t display = {0};\n  ui_port_display(&display);\n  ui_init(&display);\n  for (;;) { ui_tick(elapsed_ms); mui_refresh_step(); }\n\n"
                            "Program the .bin files in the project's output folder at the addresses in assets.h.\n");
        return r;
    }

    QString defaultFont() const
    {
        for (const Resource &r : m_p.resources)
            if (r.kind == Resource::Kind::Font && !assetInit(r).isEmpty()) return QStringLiteral("ui_font_%1").arg(ident(r.name));
        return {};
    }

    QString uiC() const
    {
        QString c;
        c += QStringLiteral("/* Generated by mUI Studio. Do not edit. */\n#include \"ui.h\"\n\n#include <stdlib.h>\n#include <stdlib.h>\n#include <string.h>\n\n#include \"config.h\"\n#include \"ui_assets.h\"\n#include \"ui_hooks.h\"\n");
        const bool nav = m_muis || m_usage.nav;
        c += m_muis ? QStringLiteral("#include \"muis_scripts.h\"\n#define UI_MUIS 1\n\nstatic void ui_script_call(const char *name, const char *id);\nstatic void ui_timers_clear(void);\n") : QStringLiteral("#define UI_MUIS 0\n");
        c += nav ? QStringLiteral("#define UI_NAV 1\n") : QStringLiteral("#define UI_NAV 0\n");
        const bool copies = !m_templates.empty() && m_muis;
        if (m_muis) c += QStringLiteral("\nstatic mui_obj_t *g_target;      /* the element of the handler that runs */\n");
        c += QStringLiteral("\ntypedef void (*ui_hook_t)(mui_obj_t *obj, mui_event_t event);\n"
                            "typedef struct { const char *id; const char *script[3]; ui_hook_t hook[3]; } ui_handlers_t;\n\n"
                            "/* Sends a click, a change, or a submit to the hook, the script function, or the screen change\n * that the element names. A name that starts with @ is a goto or back attribute. */\n"
                            "static void ui_dispatch(mui_obj_t *obj, mui_event_t ev, void *user)\n{\n    const ui_handlers_t *h = (const ui_handlers_t *)user;\n    int i = (int)ev;\n"
                            "    if (i < 0 || i > 2) return;\n    if (h->hook[i]) { h->hook[i](obj, ev); return; }\n    if (!h->script[i]) return;\n"
                            "#if UI_NAV\n    if (h->script[i][0] == '@') {\n#if MUI_CFG_CLICK_UP\n        mui_event_stop();             /* the innermost goto or back wins */\n#endif\n        ui_navigate_request(strcmp(h->script[i], \"@back\") ? h->script[i] + 6 : \"\");\n        return;\n    }\n#endif\n"
                            "#if UI_MUIS\n    ui_script_call(h->script[i], h->id);\n#endif\n    (void)obj;\n}\n\n");
        if (m_muis)
            c.replace(QStringLiteral("    ui_script_call(h->script[i], h->id);\n"),
                      QStringLiteral("    {\n        mui_obj_t *const before = g_target;\n        g_target = obj;\n        ui_script_call(h->script[i], h->id);\n        g_target = before;\n    }\n"));
        if (m_usage.tags.contains(QStringLiteral("dialog")))
            c += QStringLiteral("/* A dialog deletes itself when the user answers. This runs the handler while the dialog still\n"
                                " * exists, so that it can read `who->choice`, and then clears the pointers to it, so that\n"
                                " * nothing reads a deleted dialog afterward. */\n"
                                "#define UI_DIALOGS 1\ntypedef struct { const ui_handlers_t *handlers; mui_obj_t **id; mui_obj_t **popup; } ui_dialog_t;\n\n"
                                "static void ui_dialog_dispatch(mui_obj_t *obj, mui_event_t ev, void *user)\n{\n    const ui_dialog_t *d = (const ui_dialog_t *)user;\n"
                                "    ui_dispatch(obj, ev, (void *)d->handlers);\n    if (ev != MUI_EV_CLICKED) return;\n"
                                "    if (d->id) *d->id = NULL;\n    *d->popup = NULL;\n}\n\n");
        c += QStringLiteral("/* A widget that sizes itself to its text gets that size again when the text arrives,\n * unless the screen fixed the size. */\n"
                            "static void ui_fit(mui_obj_t *o, int fixed_w, int fixed_h, int extra_w, int extra_h, const char *text)\n{\n"
                            "    const mui_font_t *font = mui_obj_style(o)->font;\n    mui_rect_t r = mui_obj_screen_rect(o);\n"
                            "    int w = fixed_w ? r.w : mui_text_width(font, text) + extra_w;\n    int h = fixed_h ? r.h : mui_font_height(font) + extra_h;\n"
                            "    mui_obj_set_size(o, (int16_t)w, (int16_t)h);\n}\n\n");

        if (m_muis) c += QStringLiteral("typedef struct { const char *id; mui_obj_t **object; } ui_element_t;\n\n");
        for (const ScreenCode &s : m_codes) {
            c += QStringLiteral("/* ---- screen \"%1\" */\n\nstatic mui_obj_t *ui_%2_root;\n").arg(s.name, s.sid);
            for (const QString &g : s.globals) c += g + QLatin1Char('\n');
            c += QLatin1Char('\n') + s.tables + QLatin1Char('\n');
            c += QStringLiteral("static bool %1_create(void)\n{\n").arg(s.sid);
            if (s.count > 0) {
                QStringList vars;
                for (int i = 1; i <= s.count; ++i) vars << QStringLiteral("*o%1 = NULL").arg(i);
                c += QStringLiteral("    mui_obj_t %1;\n").arg(vars.join(QStringLiteral(", ")));
            }
            c += s.body + QStringLiteral("    return true;\n}\n\n") + s.after;
            if (m_muis) {
                c += QStringLiteral("static const ui_element_t k_%1_elements[] = {\n").arg(s.sid);
                for (int i = 0; i < s.ids.size(); ++i) c += QStringLiteral("    { %1, &%2 },\n").arg(cString(s.ids[i]), s.publicIds[i]);
                c += QStringLiteral("    { NULL, NULL }\n};\n\n");
            }
            c += QStringLiteral("static void %1_destroy(void)\n{\n    if (ui_%1_root) mui_obj_delete(ui_%1_root);\n    ui_%1_root = NULL;\n").arg(s.sid);
            for (const QString &p : s.popups) c += QStringLiteral("    if (%1 && mui_obj_valid(%1)) mui_obj_delete(%1);\n    %1 = NULL;\n").arg(p);
            for (const QString &g : s.globals)
                if (!g.startsWith(QLatin1String("static"))) c += QStringLiteral("    %1 = NULL;\n").arg(QString(g).remove(QStringLiteral("mui_obj_t *")).chopped(1));
            c += QStringLiteral("}\n\n");
        }

        c += QStringLiteral("/* ---- the screens */\n\ntypedef struct {\n    const char *name;\n    bool (*create)(void);\n    void (*destroy)(void);\n    mui_obj_t **root;\n#if UI_MUIS\n    uint8_t number;                  /* of the screen in muis_scripts.c, or 0 */\n    const ui_element_t *elements;\n#endif\n} ui_screen_t;\n\n"
                            "static const ui_screen_t k_screens[] = {\n");
        for (const ScreenCode &s : m_codes)
            c += QStringLiteral("    { %1, %2_create, %2_destroy, &ui_%2_root%3 },\n").arg(cString(s.name), s.sid,
                                                                          m_muis ? QStringLiteral(", %1, k_%2_elements").arg(m_screenNumbers.value(s.name)).arg(s.sid) : QString());
        c += QStringLiteral("};\n\n#define UI_SCREEN_COUNT (sizeof k_screens / sizeof k_screens[0])\n#define UI_STACK 4\n\n"
                            "static const ui_screen_t *g_current;\nstatic const ui_screen_t *g_stack[UI_STACK];\nstatic int g_depth;\n\n"
                            "static const ui_screen_t *ui_find(const char *name)\n{\n    for (size_t i = 0; i < UI_SCREEN_COUNT; i++)\n        if (!strcmp(k_screens[i].name, name)) return &k_screens[i];\n    return NULL;\n}\n\n"
                            "static bool ui_open(const ui_screen_t *s)\n{\n#if UI_MUIS\n    if (g_current) muis_enter(0);     /* on_close, while its screen is still there */\n#endif\n    if (g_current) g_current->destroy();\n    g_current = NULL;\n"
                            "#ifdef UI_COPIES\n    /* a dialog of a template is not a child of the screen */\n    for (int i = 0; i < UI_COPIES; i++)\n        if (g_copies[i].root && mui_obj_valid(g_copies[i].root)) mui_obj_delete(g_copies[i].root);\n    memset(g_copies, 0, sizeof g_copies);\n#endif\n"
                            "    if (!s->create()) { s->destroy(); return false; }\n    g_current = s;\n#if UI_MUIS\n    ui_timers_clear();\n    muis_enter(s->number);\n    muis_bind();\n#endif\n    return true;\n}\n\n"
                            "bool ui_show(const char *screen)\n{\n    const ui_screen_t *s = ui_find(screen);\n    if (!s) return false;\n    g_depth = 0;\n    return ui_open(s);\n}\n\n");
        if (!m_templates.empty()) {
            c += copyTable() + m_copyCode;
            c += QStringLiteral("mui_obj_t *ui_add(mui_obj_t *parent, const char *name)\n{\n    if (!parent) parent = g_current ? *g_current->root : NULL;\n    if (!parent || !name) return NULL;\n") +
                 (m_muis ? QStringLiteral("    if (!ui_copy_slot()) muis_print(\"template(): no room for another copy. Build with a larger UI_COPIES.\");\n") : QString()) + m_addCases +
                 QStringLiteral("    return NULL;\n}\n\n");
        }
        if (m_muis) {
            QString elementGlue = QString::fromLatin1(kElementGlue), systemGlue = QString::fromLatin1(kSystemGlue);
            if (copies) {
                auto change = [](QString &glue, const char *from, const char *to) {
                    Q_ASSERT(glue.contains(QLatin1String(from)));
                    glue.replace(QLatin1String(from), QLatin1String(to));
                };
                change(elementGlue, "    const int32_t self = id[0]", "    char copy[32];\n    id = ui_copy_id(g_target, id, copy);\n    const int32_t self = id[0]");
                change(elementGlue, "    for (; e && e->id; e++)\n        if (!strcmp(e->id, id))", "    if (id[0] == '#') return ui_copy_element(id);\n    for (; e && e->id; e++)\n        if (!strcmp(e->id, id))");
                change(systemGlue, "        for (; e && e->id; e++)\n            if (*e->object == from", "        if (from && ui_copy_around(from)) {\n            char copy[32];\n            const ui_copy_t *c = ui_copy_around(from);\n            const char *part = \"\";\n            for (int i = 0; c->names[i]; i++)\n                if (c->parts[i] == from) part = c->names[i];\n            strcpy((char *)texts[0], ui_copy_id(from, part, copy));\n            *result = 1;\n            return true;\n        }\n        for (; e && e->id; e++)\n            if (*e->object == from");
                change(systemGlue, "        mui_obj_delete(o);\n", "        ui_copy_forget(o, false);\n        mui_obj_delete(o);\n");
                change(systemGlue, "        while (o->child) mui_obj_delete(o->child);\n", "        ui_copy_forget(o, true);\n        while (o->child) mui_obj_delete(o->child);\n");
                elementGlue += QStringLiteral("/* ---- what the scripts call to add a copy */\n\n") + m_addCode +
                               QStringLiteral("int muis_event_copy(void)\n{\n    const ui_copy_t *c = ui_copy_around(g_target);\n    return c ? c->number : 0;\n}\n\n");
            }
            c += elementGlue + systemGlue;
        }
        const QString font = defaultFont();
        if (hasExternal())
            c += QStringLiteral("#include \"ui_port.h\"\n\n#ifndef UI_STORAGE_BUFFER\n#define UI_STORAGE_BUFFER 512     /* Bytes for reading external memory. */\n#endif\n\nstatic const mui_storage_t k_storage = { ui_port_read, ui_port_idle, 0, 0, 0 };\n\n");
        QStringList staticKinds;      // the kinds of memory (MUI_MEM_*) that are static blocks
        bool allocKinds = false;
        for (const QString &f : { QStringLiteral("screen"), QStringLiteral("image"), QStringLiteral("display"), QStringLiteral("storage") }) {
            if (Targets::memAlloc(m_p.target, f)) allocKinds = true;
            else staticKinds << f;
        }
        const bool arenas = !staticKinds.isEmpty();
        if (arenas) {
            c += QStringLiteral("/* The static features: each kind of memory has a block of its own that is fixed when you build (its size is in\n * config.h). A block has a header of 8 bytes that keeps its size, and a freed block waits in a list to be used again. */\n"
                                "typedef union ui_block { struct { size_t size; union ui_block *next; } h; uint64_t align; } ui_block_t;\n"
                                "typedef struct { uint8_t *mem; size_t size, used; ui_block_t *free; } ui_arena_t;\n\n"
                                "static ui_arena_t g_arena[4];     /* by kind: MUI_MEM_SCREEN, IMAGE, DISPLAY, STORAGE. mem is NULL for a kind that is allocated */\n");
            if (allocKinds) c += QStringLiteral("#ifndef UI_MALLOC\n#define UI_MALLOC(n) malloc(n)     /* Define these to send an allocated feature to your own heap. */\n#define UI_FREE(p) free(p)\n#endif\n\n");
            for (const QString &f : std::as_const(staticKinds))
                c += QStringLiteral("static uint64_t g_mem_%1[(MUI_RT_MEM_%2_SIZE * (sizeof(void *) / 4) + 7) / 8];\n").arg(f, f.toUpper());
            c += QStringLiteral("\nstatic void *ui_alloc(size_t n, uint8_t kind, void *ctx)\n{\n    ui_arena_t *a = kind < 4 ? &g_arena[kind] : NULL;\n    ui_block_t **link;\n    (void)ctx;\n");
            c += allocKinds ? QStringLiteral("    if (!a || !a->mem) return UI_MALLOC(n);\n") : QStringLiteral("    if (!a || !a->mem) return NULL;\n");
            c += QStringLiteral("    n = (n + 7) & ~(size_t)7;\n    for (link = &a->free; *link; link = &(*link)->h.next)\n        if ((*link)->h.size >= n) {\n            ui_block_t *b = *link;\n            *link = b->h.next;\n            return b + 1;\n        }\n"
                                "    if (a->used + sizeof(ui_block_t) + n > a->size) return NULL;\n    {\n        ui_block_t *b = (ui_block_t *)(a->mem + a->used);\n        a->used += sizeof(ui_block_t) + n;\n        b->h.size = n;\n        return b + 1;\n    }\n}\n\n"
                                "static void ui_release(void *p, uint8_t kind, void *ctx)\n{\n    ui_arena_t *a = kind < 4 ? &g_arena[kind] : NULL;\n    (void)ctx;\n    if (!p) return;\n    if (!a || !a->mem) {\n");
            c += allocKinds ? QStringLiteral("        UI_FREE(p);\n") : QString();
            c += QStringLiteral("        return;\n    }\n    {\n        ui_block_t *b = (ui_block_t *)p - 1;\n        b->h.next = a->free;\n        a->free = b;\n    }\n}\n\n");
        }
        c += QStringLiteral("bool ui_init(const mui_display_t *display)\n{\n%2    if (!mui_init(display)) return false;\n    %1();                 /* The style of the project, as Studio shows it. */\n").arg(m_p.display.styleFunction(), arenas ? [&] {
            QString s;
            const QStringList names = { QStringLiteral("screen"), QStringLiteral("image"), QStringLiteral("display"), QStringLiteral("storage") };
            for (int k = 0; k < 4; ++k)
                if (staticKinds.contains(names[k])) s += QStringLiteral("    g_arena[%1].mem = (uint8_t *)g_mem_%2;\n    g_arena[%1].size = sizeof g_mem_%2;\n").arg(k).arg(names[k]);
            return s + QStringLiteral("    mui_set_allocator(ui_alloc, ui_release, NULL);\n");
        }() : QString());
        if (hasExternal()) c += QStringLiteral("    if (!mui_storage_init(&k_storage, NULL, UI_STORAGE_BUFFER)) return false;\n");
        if (!font.isEmpty()) c += QStringLiteral("    mui_style()->font = &%1;\n").arg(font);
        if (m_muis) c += QStringLiteral("    if (!muis_init()) return false;\n");
        c += QStringLiteral("    return ui_open(&k_screens[0]);\n}\n\n");
        if (nav)
            c += QStringLiteral("#if UI_NAV\n/* A change of screen waits for the next ui_tick(), so that a handler never deletes its own element. */\n"
                                "static char g_nav[24];\nstatic bool g_nav_set;\n\n"
                                "void ui_navigate_request(const char *name)\n{\n    if (strlen(name) >= sizeof g_nav) return;\n    strcpy(g_nav, name);\n    g_nav_set = true;\n}\n#endif\n\n");
        c += QStringLiteral("void ui_tick(uint32_t ms)\n{\n    mui_tick(ms);\n#if UI_MUIS\n    ui_timers_run(ms);\n#endif\n"
                            "#if UI_NAV\n    if (g_nav_set) {\n        g_nav_set = false;\n        if (g_nav[0]) {\n            const ui_screen_t *s = ui_find(g_nav);\n            if (s) {\n                if (g_depth < UI_STACK) g_stack[g_depth++] = g_current;\n                ui_open(s);\n            }\n"
                            "        } else if (g_depth > 0) {\n            ui_open(g_stack[--g_depth]);\n        }\n    }\n#endif\n#if UI_MUIS\n    muis_bind();\n#endif\n}\n");
        return c;
    }

    const Project &m_p;
    const StaticExportOptions &m_o;
    StaticExportReport &m_r;
    std::vector<std::unique_ptr<Screen>> m_screens;
    std::vector<std::unique_ptr<Screen>> m_templates;
    QString m_copyCode, m_addCode, m_addCases;  // the builders of the templates, and what adds copies
    int m_maxParts = 0;
    QHash<QString, const Resource *> m_res;
    QSet<QString> m_usedRes;
    bool m_muis = false;            // the scripts are in the typed language
    QString m_muisHeader, m_muisSource;
    QHash<QString, int> m_screenNumbers;
    QHash<QString, QHash<QString, bool>> m_typedFunctions;     // by screen: name, and whether it fits a handler
    Usage m_usage;
    QStringList m_hooks;
    QList<ScreenCode> m_codes;
    QList<PlacedAsset> m_assets;
    QString m_assetsHeader, m_cur;
};

}  // namespace

StaticExportReport run(const Project &project, const StaticExportOptions &options)
{
    StaticExportReport r;
    Builder(project, options, r).run();
    if (const QString w = project.assetsWarning(); !w.isEmpty()) r.warnings << w;
    return r;
}

}  // namespace StaticExporter
