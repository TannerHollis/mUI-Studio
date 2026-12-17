#include "core/ScriptIntel.h"

#include <algorithm>
#include <QRegularExpression>
#include <QSet>

#include "core/ScriptSyntax.h"

extern "C" {
#include "mui/mui_rt_lang.h"
#include "mui/mui_rt_schema.h"
}

namespace ScriptIntel {
namespace {

bool isStart(QChar c) { return c.isLetter() || c == QLatin1Char('_'); }
bool isPart(QChar c) { return c.isLetterOrNumber() || c == QLatin1Char('_'); }

QString kindName(uint8_t kind)
{
    switch (kind) {
    case MUI_RT_LANG_NUMBER: return QStringLiteral("number");
    case MUI_RT_LANG_TEXT: return QStringLiteral("text");
    case MUI_RT_LANG_ELEMENT: return QStringLiteral("element");
    case MUI_RT_LANG_NAME: return QStringLiteral("function name");
    case MUI_RT_LANG_ANY: return QStringLiteral("number or text");
    default: return QString();
    }
}

QString typeName(const mui_rt_schema_row_t *r)
{
    switch (r->type) {
    case MUI_RT_SCHEMA_NUMBER: return QStringLiteral("number");
    case MUI_RT_SCHEMA_BOOL: return QStringLiteral("0 or 1");
    case MUI_RT_SCHEMA_TEXT: return QStringLiteral("text");
    case MUI_RT_SCHEMA_COLOR: return QStringLiteral("color");
    case MUI_RT_SCHEMA_SIZE: return QStringLiteral("pixels or %");
    case MUI_RT_SCHEMA_CHOICE: return QString::fromUtf8(r->choices ? r->choices : "").replace(QLatin1Char(','), QStringLiteral(" | "));
    }
    return QString();
}

QStringList parameters(const mui_rt_lang_func_t *f)
{
    QStringList out;
    for (int i = 0; i < f->count; ++i) {
        const QString n = QString::fromUtf8(f->param[i]);
        out << (i < f->required ? n : QStringLiteral("[%1]").arg(n));
    }
    return out;
}

// The text before `position` on its line, if the cursor is in code. A string or a comment
// that is open at `position` gives false.
bool codeBefore(const QString &text, int position, QString *line, int *lineStart)
{
    position = qBound(0, position, int(text.size()));
    const int start = text.lastIndexOf(QLatin1Char('\n'), position - 1) + 1;
    *line = text.mid(start, position - start);
    *lineStart = start;
    QChar quote;
    for (QChar c : *line) {
        if (quote.isNull()) {
            if (c == QLatin1Char('#')) return false;
            if (c == QLatin1Char('"') || c == QLatin1Char('\'')) quote = c;
        } else if (c == quote) {
            quote = QChar();
        }
    }
    return quote.isNull();
}

const mui_rt_lang_func_t *findFunction(const QString &name)
{
    for (size_t i = 0; auto *f = mui_rt_lang_function(i); ++i)
        if (name == QLatin1String(f->name)) return f;
    return nullptr;
}

const mui_rt_lang_func_t *findMethod(const QString &name)
{
    for (size_t i = 0; auto *f = mui_rt_lang_method(i); ++i)
        if (name == QLatin1String(f->name)) return f;
    return nullptr;
}

// The functions that the script itself declares, with their parameters, and the names it declares.
struct Declared {
    QHash<QString, QStringList> functions;
    QStringList variables;
};

Declared declarations(const QString &text)
{
    Declared d;
    static const QRegularExpression fn(QStringLiteral("^\\s*func\\s+([A-Za-z_]\\w*)\\s*\\(([^)]*)\\)"), QRegularExpression::MultilineOption);
    static const QRegularExpression var(QStringLiteral("^\\s*(?:var|array)\\s+([A-Za-z_]\\w*)"), QRegularExpression::MultilineOption);
    for (auto it = fn.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        QStringList ps;
        for (const QString &p : m.captured(2).split(QLatin1Char(','), Qt::SkipEmptyParts)) ps << p.trimmed();
        d.functions.insert(m.captured(1), ps);
    }
    for (auto it = var.globalMatch(text); it.hasNext();) d.variables << it.next().captured(1);
    return d;
}

Item memberItem(const mui_rt_schema_row_t *r)
{
    Item it;
    it.label = it.insert = QString::fromUtf8(r->name);
    it.kind = ItemKind::Member;
    QString note = typeName(r);
    if (r->access == MUI_RT_SCHEMA_READ_ONLY) note += QStringLiteral(" · read-only");
    if (r->access == MUI_RT_SCHEMA_WRITE_ONLY) note += QStringLiteral(" · write-only");
    it.detail = note;
    it.doc = QObject::tr("A member of %1. Type: %2.").arg(QString::fromUtf8(r->tag) == QLatin1String("*") ? QObject::tr("every element") : QObject::tr("a %1").arg(QString::fromUtf8(r->tag)), note);
    return it;
}

Item callItem(const mui_rt_lang_func_t *f, ItemKind kind)
{
    Item it;
    it.label = QString::fromUtf8(f->name);
    it.kind = kind;
    it.insert = it.label + QStringLiteral("()");
    it.caretBack = f->count ? 1 : 0;
    it.detail = QStringLiteral("(%1)").arg(parameters(f).join(QStringLiteral(", ")));
    it.doc = QString::fromUtf8(f->doc);
    it.runtimeOnly = !f->export_ok;
    return it;
}

int rank(const Item &i, const QString &prefix)
{
    int r = i.label.startsWith(prefix, Qt::CaseSensitive) ? 0 : 10;
    switch (i.kind) {
    case ItemKind::Variable: r += 0; break;
    case ItemKind::Element: r += 1; break;
    case ItemKind::Function: case ItemKind::Method: r += 2; break;
    case ItemKind::Member: case ItemKind::Event: r += 2; break;
    case ItemKind::Keyword: r += 3; break;
    case ItemKind::Constant: r += 4; break;
    }
    if (i.runtimeOnly) r += 20;
    if (i.detail.contains(QStringLiteral("read-only"))) r += 5;
    return r;
}

}  // namespace

// ----------------------------------------------------------------- the context

Context contextAt(const QString &text, int position)
{
    Context c;
    // The first argument of find() is a string, and it names an element of the screen.
    {
        position = qBound(0, position, int(text.size()));
        const int start = text.lastIndexOf(QLatin1Char('\n'), position - 1) + 1;
        const QString head = text.mid(start, position - start);
        static const QRegularExpression findCall(QStringLiteral("\\bfind\\s*\\(\\s*([\"'])([A-Za-z0-9_$.-]*)$"));
        const QRegularExpressionMatch m = findCall.match(head);
        QString before;
        int ignored = 0;
        if (m.hasMatch() && codeBefore(text, start + m.capturedStart(), &before, &ignored)) {
            c.kind = Context::FindId;
            c.prefix = m.captured(2);
            c.prefixStart = position - int(c.prefix.size());
            return c;
        }
    }
    QString line;
    int lineStart = 0;
    if (!codeBefore(text, position, &line, &lineStart)) return c;
    int i = int(line.size());
    while (i > 0 && isPart(line[i - 1])) --i;
    // A word can't start with a digit, so `12` is a number and not a name.
    if (i < line.size() && line[i].isDigit()) return c;
    c.prefix = line.mid(i);
    c.prefixStart = lineStart + i;
    c.kind = Context::Word;

    int d = i;
    while (d > 0 && line[d - 1] == QLatin1Char(' ')) --d;
    if (d > 0 && line[d - 1] == QLatin1Char('.')) {
        int e = d - 1;
        while (e > 0 && line[e - 1] == QLatin1Char(' ')) --e;
        int b = e;
        while (b > 0 && isPart(line[b - 1])) --b;
        if (b < e) {
            c.kind = Context::Member;
            c.base = line.mid(b, e - b);
            const QString before = line.left(b).trimmed();
            c.statementStart = before.isEmpty();
            c.handlerEvent = before == QLatin1String("on");
        }
    }
    return c;
}

// ------------------------------------------------------------------ completion

namespace {
// Where `position` is in a source of the typed language: whether it is in code, and the function around it.
bool typedCodeAt(const QString &text, int position, QString *function)
{
    enum { Code, Line, Block, String, Char } in = Code;
    int depth = 0;
    QString word, candidate, around;
    for (int i = 0; i < position && i < text.size(); ++i) {
        const QChar c = text[i], next = i + 1 < text.size() ? text[i + 1] : QChar();
        if (in == Line) {
            if (c == QLatin1Char('\n')) in = Code;
        } else if (in == Block) {
            if (c == QLatin1Char('*') && next == QLatin1Char('/')) { in = Code; ++i; }
        } else if (in == String || in == Char) {
            if (c == QLatin1Char('\\')) ++i;
            else if (c == QLatin1Char(in == String ? '"' : '\'') || c == QLatin1Char('\n')) in = Code;
        } else if (c == QLatin1Char('/') && next == QLatin1Char('/')) {
            in = Line;
        } else if (c == QLatin1Char('/') && next == QLatin1Char('*')) {
            in = Block;
            ++i;
        } else if (c == QLatin1Char('"')) {
            in = String;
        } else if (c == QLatin1Char('\'')) {
            in = Char;
        } else if (isPart(c)) {
            if (i == 0 || !isPart(text[i - 1])) word.clear();
            word += c;
        } else if (c == QLatin1Char('(') && depth == 0) {
            candidate = word;
        } else if (c == QLatin1Char('{')) {
            if (depth++ == 0) around = candidate;
        } else if (c == QLatin1Char('}') && depth > 0 && --depth == 0) {
            around.clear();
            candidate.clear();
        }
    }
    if (function) *function = depth ? around : candidate;
    return in == Code;
}

// The members that the compiler allows for a tag. An unknown tag has all of them.
QStringList membersOf(const QString &tag)
{
    static const QStringList known = { "label", "button", "checkbox", "toggle", "slider", "progress", "textfield", "panel",
                                       "image", "row", "column", "grid", "separator", "tabview", "tab", "dialog", "keyboard", "listbox", "scrollview",
                                       "combobox", "roller", "radio", "textarea", "arc", "spinner", "scrollbar", "tooltip", "chart" };
    const bool any = !known.contains(tag);
    QStringList out{ "x", "y", "w", "h", "hidden", "enabled", "opacity" };
    if (any || tag == QLatin1String("checkbox") || tag == QLatin1String("toggle") || tag == QLatin1String("radio")) out << "checked";
    if (any || tag == QLatin1String("slider") || tag == QLatin1String("progress") || tag == QLatin1String("arc") || tag == QLatin1String("scrollbar")) out << "value";
    if (any || tag == QLatin1String("tabview") || tag == QLatin1String("listbox") || tag == QLatin1String("combobox") ||
        tag == QLatin1String("roller"))
        out << "selected";
    if (any || tag == QLatin1String("label") || tag == QLatin1String("button") || tag == QLatin1String("textfield")) out << "text";
    return out;
}
}  // namespace

Context typedContextAt(const QString &text, int position)
{
    Context ctx;
    position = qBound(0, position, int(text.size()));
    // The argument of asset() is a string, and it names a data asset.
    static const QRegularExpression assetCall(QStringLiteral("\\basset\\s*\\(\\s*\"([A-Za-z0-9_]*)$"));
    const int lineAt = position ? int(text.lastIndexOf(QLatin1Char('\n'), position - 1)) + 1 : 0;
    const QRegularExpressionMatch m = assetCall.match(text.mid(lineAt, position - lineAt));
    if (m.hasMatch() && typedCodeAt(text, lineAt + int(m.capturedStart()), nullptr)) {
        ctx.kind = Context::AssetName;
        ctx.prefix = m.captured(1);
        ctx.prefixStart = position - int(ctx.prefix.size());
        return ctx;
    }
    if (!typedCodeAt(text, position, nullptr)) return ctx;
    int start = position;
    while (start > 0 && isPart(text[start - 1])) --start;
    ctx.prefix = text.mid(start, position - start);
    ctx.prefixStart = start;
    if (!ctx.prefix.isEmpty() && ctx.prefix[0].isDigit()) return ctx;
    int dot = 0;
    if (start >= 1 && text[start - 1] == QLatin1Char('.')) dot = 1;
    else if (start >= 2 && text.mid(start - 2, 2) == QLatin1String("->")) dot = 2;
    ctx.kind = dot ? Context::Member : Context::Word;
    int end = start - dot, from = end;
    while (dot && from > 0 && isPart(text[from - 1])) --from;
    ctx.base = text.mid(from, end - from);
    return ctx;
}

QList<Item> completeTyped(const QString &text, int position, const Scope &scope)
{
    const Context ctx = typedContextAt(text, position);
    QList<Item> out;
    if (ctx.kind == Context::None) return out;
    auto add = [&](const QString &label, const QString &detail, ItemKind kind, bool call = false, bool arguments = false) {
        if (!label.startsWith(ctx.prefix, Qt::CaseInsensitive)) return;
        Item i;
        i.label = label;
        i.insert = call ? label + QStringLiteral("()") : label;
        i.caretBack = arguments ? 1 : 0;
        i.detail = detail;
        i.kind = kind;
        out << i;
    };
    if (ctx.kind == Context::AssetName) {
        for (const QString &name : scope.assets) add(name, QObject::tr("data"), ItemKind::Constant);
    } else if (ctx.kind == Context::Member) {
        // The base can be a copy of a template: `Row *r`, or `r = list.add(Row)`.
        QString copyOf;
        if (!ctx.base.isEmpty() && !scope.elements.contains(ctx.base)) {
            const QString base = QRegularExpression::escape(ctx.base);
            const QRegularExpression declared(QStringLiteral("\\b(\\w+)\\s*\\*\\s*%1\\b|\\b%1\\s*=\\s*[\\w.]*add\\s*\\(\\s*(\\w+)\\s*\\)").arg(base));
            for (auto it = declared.globalMatch(text); it.hasNext();) {
                const QRegularExpressionMatch found = it.next();
                const QString name = found.captured(1).isEmpty() ? found.captured(2) : found.captured(1);
                if (scope.templates.contains(name)) copyOf = name;
            }
        }
        if (!copyOf.isEmpty()) {
            const QHash<QString, QString> parts = scope.templates.value(copyOf);
            for (auto it = parts.cbegin(); it != parts.cend(); ++it) add(it.key(), it.value(), ItemKind::Element);
            add(QStringLiteral("remove"), QString(), ItemKind::Method, true);
            return out;
        }
        // A part of a copy, as in `r.title.`
        if (!ctx.base.isEmpty() && !scope.elements.contains(ctx.base))
            for (const auto &parts : scope.templates)
                if (parts.contains(ctx.base)) {
                    for (const QString &m : membersOf(parts.value(ctx.base))) add(m, QString(), ItemKind::Member);
                    return out;
                }
        if (scope.elements.contains(ctx.base))
            for (const QString &m : membersOf(scope.elements.value(ctx.base))) add(m, QString(), ItemKind::Member);
        if (scope.elements.contains(ctx.base)) {
            add(QStringLiteral("remove"), QString(), ItemKind::Method, true);
            add(QStringLiteral("clear"), QString(), ItemKind::Method, true);
            for (const char *m : { "add", "animate" }) add(QLatin1String(m), QString(), ItemKind::Method, true, true);
        }
    } else {
        QString function;
        typedCodeAt(text, position, &function);
        QStringList seen;
        for (const Scope::Name &n : scope.names) {
            if (!n.function.isEmpty() && n.function != function) continue;
            if (seen.contains(n.name)) continue;
            seen << n.name;
            add(n.name, n.type, n.isFunction ? ItemKind::Function : ItemKind::Variable, n.isFunction, n.isFunction && !n.type.endsWith(QLatin1String("()")));
        }
        for (auto it = scope.elements.cbegin(); it != scope.elements.cend(); ++it) add(it.key(), it.value(), ItemKind::Element);
        for (auto it = scope.templates.cbegin(); it != scope.templates.cend(); ++it) add(it.key(), QObject::tr("template"), ItemKind::Constant);
        static const char *const words[] = { "int", "float", "bool", "char", "void", "const", "static", "persist", "if", "else", "while",
                                             "for", "do", "break", "continue", "return", "true", "false",
                                             "switch", "case", "default", "struct", "bind", "NULL" };
        for (const char *w : words) add(QLatin1String(w), QString(), ItemKind::Keyword);
        add(QStringLiteral("print"), QString(), ItemKind::Function, true, true);
        for (const char *f : { "after", "every", "cancel", "navigate", "find", "format", "parse_int", "asset", "asset_size", "asset_read",
                                "asset_text", "asset_u8", "asset_i8", "asset_u16", "asset_i16", "asset_i32" }) add(QLatin1String(f), QString(), ItemKind::Function, true, true);
        for (const char *f : { "back", "event_source", "event_stop" }) add(QLatin1String(f), QString(), ItemKind::Function, true);
    }
    const auto order = [&](const Item &i) { return (i.label.startsWith(ctx.prefix) ? 0 : 10) + (i.kind == ItemKind::Keyword ? 1 : 0); };
    std::stable_sort(out.begin(), out.end(), [&](const Item &a, const Item &b) {
        return order(a) != order(b) ? order(a) < order(b) : a.label.compare(b.label, Qt::CaseInsensitive) < 0;
    });
    // Typing a word in full leaves nothing to complete.
    if (out.size() == 1 && out.first().label == ctx.prefix) out.clear();
    return out;
}

QList<Item> complete(const QString &text, int position, const Scope &scope)
{
    const Context ctx = contextAt(text, position);
    QList<Item> items;
    if (ctx.kind == Context::None) return items;

    if (ctx.kind == Context::FindId) {
        for (auto it = scope.elements.begin(); it != scope.elements.end(); ++it) {
            Item e;
            e.label = e.insert = it.key();
            e.kind = ItemKind::Element;
            e.detail = it.value();
            e.doc = QObject::tr("The %1 with the id “%2” on this screen.").arg(it.value(), it.key());
            items << e;
        }
    } else if (ctx.kind == Context::Member) {
        if (ctx.handlerEvent) {
            for (size_t i = 0; auto *e = mui_rt_lang_event(i); ++i) {
                Item it;
                it.label = it.insert = QString::fromUtf8(e->name);
                it.kind = ItemKind::Event;
                it.doc = QString::fromUtf8(e->doc);
                it.detail = e->properties ? QString::fromUtf8(e->properties) : QStringLiteral("event");
                items << it;
            }
        } else if (ctx.base == QLatin1String("store")) {
            Item get;
            get.label = QStringLiteral("get");
            get.insert = QStringLiteral("get()");
            get.caretBack = 1;
            get.kind = ItemKind::Method;
            get.detail = QStringLiteral("(name, [fallback])");
            get.doc = QObject::tr("Reads a number from the store, or the fallback if there is none. Assign `store.name = value` to write.");
            items << get;
        } else {
            // A known element gives its own members. Anything else, such as `who` or a
            // variable that holds an element, gives the members that every element has.
            const QString tag = scope.elements.value(ctx.base);
            const bool known = !tag.isEmpty();
            for (size_t i = 0; auto *r = mui_rt_schema_at(i); ++i) {
                if (r->kind != MUI_RT_SCHEMA_MEMBER) continue;
                const QString rt = QString::fromUtf8(r->tag);
                if (rt != QLatin1String("*") && (!known || rt != tag)) continue;
                // A member that you can't read is no use on the right of an equals sign.
                if (!ctx.statementStart && r->access == MUI_RT_SCHEMA_WRITE_ONLY) continue;
                items << memberItem(r);
            }
            if (ctx.base == QLatin1String("who")) {
                Item ch;
                ch.label = ch.insert = QStringLiteral("choice");
                ch.kind = ItemKind::Member;
                ch.detail = QStringLiteral("number · read-only");
                ch.doc = QObject::tr("In a dialog's handler, the number of the button that the user pressed, or -1 for Esc.");
                items << ch;
            }
            for (size_t i = 0; auto *m = mui_rt_lang_method(i); ++i) items << callItem(m, ItemKind::Method);
        }
    } else {
        const Declared d = declarations(text);
        for (const QString &v : d.variables) {
            Item it;
            it.label = it.insert = v;
            it.kind = ItemKind::Variable;
            it.detail = QStringLiteral("variable");
            items << it;
        }
        for (auto it = d.functions.begin(); it != d.functions.end(); ++it) {
            Item f;
            f.label = it.key();
            f.insert = it.key() + QStringLiteral("()");
            f.caretBack = it.value().isEmpty() ? 0 : 1;
            f.kind = ItemKind::Function;
            f.detail = QStringLiteral("(%1)").arg(it.value().join(QStringLiteral(", ")));
            f.doc = QObject::tr("A function of this script.");
            items << f;
        }
        for (auto it = scope.elements.begin(); it != scope.elements.end(); ++it) {
            Item e;
            e.label = e.insert = it.key();
            e.kind = ItemKind::Element;
            e.detail = it.value();
            e.doc = QObject::tr("The %1 with the id “%2”.").arg(it.value(), it.key());
            items << e;
        }
        for (size_t i = 0; auto *k = mui_rt_lang_keyword(i); ++i) {
            Item it;
            it.label = it.insert = QString::fromUtf8(k->name);
            it.kind = ItemKind::Keyword;
            it.detail = QStringLiteral("keyword");
            it.doc = QString::fromUtf8(k->doc);
            it.runtimeOnly = !k->export_ok;
            items << it;
        }
        for (size_t i = 0; auto *f = mui_rt_lang_function(i); ++i) items << callItem(f, ItemKind::Function);
        for (size_t i = 0; auto *e = mui_rt_lang_event(i); ++i) {
            if (!e->constant) continue;
            Item it;
            it.label = it.insert = QString::fromUtf8(e->constant);
            it.kind = ItemKind::Constant;
            it.detail = QStringLiteral("event");
            it.doc = QString::fromUtf8(e->doc);
            items << it;
        }
        Item who;
        who.label = who.insert = QStringLiteral("who");
        who.kind = ItemKind::Variable;
        who.detail = QStringLiteral("handler parameter");
        who.doc = QObject::tr("In a handler, the element that the event came from.");
        items << who;
    }

    // Keep the words that begin with what was typed. A word that only contains it comes after.
    QList<Item> out;
    for (const Item &it : items) {
        const int at = it.label.indexOf(ctx.prefix, 0, Qt::CaseInsensitive);
        if (ctx.prefix.isEmpty() || at == 0) out << it;
    }
    // Drop a word that has the same label as an earlier, more specific one (a variable and a function).
    QSet<QString> seen;
    QList<Item> unique;
    std::stable_sort(out.begin(), out.end(), [&](const Item &a, const Item &b) {
        const int ra = rank(a, ctx.prefix), rb = rank(b, ctx.prefix);
        return ra != rb ? ra < rb : a.label.compare(b.label, Qt::CaseInsensitive) < 0;
    });
    for (const Item &it : out) {
        if (seen.contains(it.label)) continue;
        seen.insert(it.label);
        unique << it;
    }
    // Typing a word in full leaves nothing to complete.
    if (unique.size() == 1 && unique[0].label == ctx.prefix && unique[0].kind != ItemKind::Function && unique[0].kind != ItemKind::Method) return {};
    return unique;
}

// ------------------------------------------------------------------- the call

Call callAt(const QString &text, int position)
{
    Call call;
    position = qBound(0, position, int(text.size()));
    QString line;
    int lineStart = 0;
    if (!codeBefore(text, position, &line, &lineStart)) return call;

    // Walk back on this line for an open parenthesis that has no match yet.
    int depth = 0, commas = 0;
    QChar quote;
    int open = -1;
    for (int i = int(line.size()) - 1; i >= 0; --i) {
        const QChar c = line[i];
        if (!quote.isNull()) {
            if (c == quote) quote = QChar();
            continue;
        }
        if (c == QLatin1Char('"') || c == QLatin1Char('\'')) quote = c;
        else if (c == QLatin1Char(')') || c == QLatin1Char(']') || c == QLatin1Char('}')) ++depth;
        else if (c == QLatin1Char('[') || c == QLatin1Char('{')) { if (depth == 0) return call; --depth; }
        else if (c == QLatin1Char('(')) {
            if (depth == 0) { open = i; break; }
            --depth;
        } else if (c == QLatin1Char(',') && depth == 0) ++commas;
    }
    if (open < 0) return call;
    int e = open;
    while (e > 0 && line[e - 1] == QLatin1Char(' ')) --e;
    int b = e;
    while (b > 0 && isPart(line[b - 1])) --b;
    if (b == e) return call;
    call.name = line.mid(b, e - b);
    call.argument = commas;

    int d = b;
    while (d > 0 && line[d - 1] == QLatin1Char(' ')) --d;
    const bool method = d > 0 && line[d - 1] == QLatin1Char('.');
    if (method) {
        int be = d - 1, bb = be;
        while (bb > 0 && isPart(line[bb - 1])) --bb;
        call.base = line.mid(bb, be - bb);
    }
    const mui_rt_lang_func_t *f = method ? findMethod(call.name) : findFunction(call.name);
    if (f) {
        call.parameters = parameters(f);
        call.result = kindName(f->result);
        call.doc = QString::fromUtf8(f->doc);
        call.runtimeOnly = !f->export_ok;
        call.valid = true;
    } else if (!method) {
        const Declared decl = declarations(text);
        if (decl.functions.contains(call.name)) {
            call.parameters = decl.functions.value(call.name);
            call.doc = QObject::tr("A function of this script.");
            call.valid = true;
        }
    }
    return call;
}

Call callAtTyped(const QString &text, int position, const Scope &scope)
{
    Call call;
    position = qBound(0, position, int(text.size()));
    QString function;
    if (!typedCodeAt(text, position, &function)) {
        // Inside a string, the call around it still counts, so find where the string starts.
        int q = position - 1;
        while (q >= 0 && text[q] != QLatin1Char('\n') && !(typedCodeAt(text, q, nullptr) && (text[q] == QLatin1Char('"') || text[q] == QLatin1Char('\'')))) --q;
        if (q < 0 || text[q] == QLatin1Char('\n')) return call;
    }
    // The brackets that are open at the cursor, and the commas at the level of each.
    struct Open { QChar bracket; int at = 0, commas = 0; };
    QList<Open> open;
    for (int i = 0; i < position; ++i) {
        const QChar c = text[i], next = i + 1 < position ? text[i + 1] : QChar();
        if (c == QLatin1Char('/') && next == QLatin1Char('/')) {
            while (i < position && text[i] != QLatin1Char('\n')) ++i;
        } else if (c == QLatin1Char('/') && next == QLatin1Char('*')) {
            const int end = int(text.indexOf(QLatin1String("*/"), i + 2));
            i = end < 0 ? position : end + 1;
        } else if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
            for (++i; i < position && text[i] != c && text[i] != QLatin1Char('\n'); ++i)
                if (text[i] == QLatin1Char('\\')) ++i;
        } else if (c == QLatin1Char('(') || c == QLatin1Char('[') || c == QLatin1Char('{')) {
            open.append({ c, i, 0 });
        } else if ((c == QLatin1Char(')') || c == QLatin1Char(']') || c == QLatin1Char('}')) && !open.isEmpty()) {
            open.removeLast();
        } else if (c == QLatin1Char(',') && !open.isEmpty()) {
            ++open.last().commas;
        }
    }
    while (!open.isEmpty() && open.last().bracket == QLatin1Char('[')) open.removeLast();
    if (open.isEmpty() || open.last().bracket != QLatin1Char('(')) return call;

    int end = open.last().at;
    while (end > 0 && text[end - 1] == QLatin1Char(' ')) --end;
    int start = end;
    while (start > 0 && isPart(text[start - 1])) --start;
    const QString name = text.mid(start, end - start);
    int dot = 0;
    if (start >= 1 && text[start - 1] == QLatin1Char('.')) dot = 1;
    else if (start >= 2 && text.mid(start - 2, 2) == QLatin1String("->")) dot = 2;

    struct Sig { const char *name, *parameters, *result; bool method; };
    static const Sig built[] = {
        { "after", "int ms, f", "int", false },        { "every", "int ms, f", "int", false },
        { "cancel", "int timer", "bool", false },      { "navigate", "\"screen\"", "bool", false },
        { "back", "", "bool", false },                 { "find", "\"id\"", "element", false },
        { "event_source", "", "element", false },      { "event_stop", "", "", false },
        { "print", "value", "", false },               { "format", "char dst[], \"format\", values...", "", false },
        { "asset", "\"name\"", "int", false },           { "asset_size", "int asset", "int", false },
        { "asset_read", "int asset, int offset, dst[]", "int", false },
        { "asset_text", "int asset, int offset, char dst[]", "int", false },
        { "asset_u8", "int asset, int offset", "int", false },  { "asset_i8", "int asset, int offset", "int", false },
        { "asset_u16", "int asset, int offset", "int", false }, { "asset_i16", "int asset, int offset", "int", false },
        { "asset_i32", "int asset, int offset", "int", false },
        { "len", "array", "int", false },              { "parse_int", "const char s[]", "int", false },
        { "strlen", "const char s[]", "int", false },
        { "strcmp", "const char a[], const char b[]", "int", false },
        { "strcpy", "char dst[], const char src[]", "", false }, { "strcat", "char dst[], const char src[]", "", false },
        { "remove", "", "", true },                    { "clear", "", "", true },
        { "add", "Template", "element", true },
        { "animate", "\"member\", int to, int ms", "bool", true },
    };
    auto split = [](const QString &p) {
        QStringList out;
        for (const QString &one : p.split(QLatin1Char(','), Qt::SkipEmptyParts)) out << one.trimmed();
        return out;
    };
    for (const Sig &s : built) {
        if (name != QLatin1String(s.name) || s.method != (dot != 0)) continue;
        call.valid = true;
        call.parameters = split(QString::fromUtf8(s.parameters));
        call.result = QString::fromLatin1(s.result);
    }
    if (!call.valid && !dot) {
        for (const Scope::Name &n : scope.names) {
            if (!n.isFunction || n.name != name) continue;
            const int from = int(n.type.indexOf(QLatin1Char('('))), to = int(n.type.lastIndexOf(QLatin1Char(')')));
            if (from < 0 || to < from) continue;
            call.valid = true;
            call.parameters = split(n.type.mid(from + 1, to - from - 1));
            if (call.parameters == QStringList{ "void" }) call.parameters.clear();
            call.result = n.type.left(from).section(QLatin1Char(' '), 0, -2);
            break;
        }
    }
    if (!call.valid) return call;
    call.name = name;
    if (dot) {
        int to = start - dot, from = to;
        while (from > 0 && isPart(text[from - 1])) --from;
        call.base = text.mid(from, to - from);
    }
    call.argument = open.last().commas;
    // The values of a format all belong to the last entry.
    if (!call.parameters.isEmpty() && call.parameters.last().endsWith(QLatin1String("...")))
        call.argument = qMin(call.argument, int(call.parameters.size()) - 1);
    return call;
}

QString signatureText(const Call &c)
{
    if (!c.valid) return QString();
    QString s = (c.base.isEmpty() ? QString() : c.base + QLatin1Char('.')) + c.name + QStringLiteral("(") + c.parameters.join(QStringLiteral(", ")) + QStringLiteral(")");
    if (!c.result.isEmpty()) s += QStringLiteral(" → ") + c.result;
    return s;
}

// ------------------------------------------------------------------------ help

Help helpAt(const QString &text, int position, const Scope &scope)
{
    Help h;
    position = qBound(0, position, int(text.size()));
    int b = position, e = position;
    while (b > 0 && isPart(text[b - 1])) --b;
    while (e < text.size() && isPart(text[e])) ++e;
    if (b == e || !isStart(text[b])) return h;
    QString line;
    int lineStart = 0;
    if (!codeBefore(text, b, &line, &lineStart)) return h;
    const QString word = text.mid(b, e - b);

    int d = int(line.size());
    while (d > 0 && line[d - 1] == QLatin1Char(' ')) --d;
    const bool afterDot = d > 0 && line[d - 1] == QLatin1Char('.');
    int q = e;
    while (q < text.size() && text[q] == QLatin1Char(' ')) ++q;
    const bool call = q < text.size() && text[q] == QLatin1Char('(');

    if (afterDot) {
        const Context ctx = contextAt(text, e);
        const QString tag = scope.elements.value(ctx.base);
        if (call) {
            if (const auto *m = findMethod(word)) {
                Call c;
                c.name = word; c.base = ctx.base; c.valid = true;
                c.parameters = parameters(m);
                c.result = kindName(m->result);
                h.title = signatureText(c);
                h.doc = QString::fromUtf8(m->doc);
                if (!m->export_ok) h.doc += QObject::tr(" The static C export doesn't support it.");
                return h;
            }
        }
        for (size_t i = 0; auto *r = mui_rt_schema_at(i); ++i) {
            if (r->kind != MUI_RT_SCHEMA_MEMBER || word != QLatin1String(r->name)) continue;
            const QString rt = QString::fromUtf8(r->tag);
            if (rt != QLatin1String("*") && !tag.isEmpty() && rt != tag) continue;
            const Item it = memberItem(r);
            h.title = ctx.base + QLatin1Char('.') + word + QStringLiteral("  ·  ") + it.detail;
            h.doc = it.doc;
            return h;
        }
        return h;
    }
    if (call) {
        Call c;
        c.name = word;
        if (const auto *f = findFunction(word)) {
            c.valid = true;
            c.parameters = parameters(f);
            c.result = kindName(f->result);
            h.title = signatureText(c);
            h.doc = QString::fromUtf8(f->doc);
            if (!f->export_ok) h.doc += QObject::tr(" The static C export doesn't support it.");
            return h;
        }
        const Declared decl = declarations(text);
        if (decl.functions.contains(word)) {
            c.valid = true;
            c.parameters = decl.functions.value(word);
            h.title = signatureText(c);
            h.doc = QObject::tr("A function of this script.");
            return h;
        }
    }
    for (size_t i = 0; auto *k = mui_rt_lang_keyword(i); ++i)
        if (word == QLatin1String(k->name)) {
            h.title = word;
            h.doc = QString::fromUtf8(k->doc);
            if (!k->export_ok) h.doc += QObject::tr(" The static C export doesn't support it.");
            return h;
        }
    if (scope.elements.contains(word)) {
        h.title = QStringLiteral("%1  ·  %2").arg(word, scope.elements.value(word));
        h.doc = QObject::tr("An element of this screen.");
        return h;
    }
    for (size_t i = 0; auto *ev = mui_rt_lang_event(i); ++i)
        if (ev->constant && word == QLatin1String(ev->constant)) {
            h.title = word;
            h.doc = QString::fromUtf8(ev->doc);
            return h;
        }
    if (declarations(text).variables.contains(word)) {
        h.title = word;
        h.doc = QObject::tr("A variable of this script.");
    }
    return h;
}

QStringList functionNames(const QString &script)
{
    QStringList out = declarations(script).functions.keys();
    out.sort(Qt::CaseInsensitive);
    return out;
}

}  // namespace ScriptIntel
