#include "core/TsToC.h"

#include <QHash>
#include <QObject>
#include <QRegularExpression>
#include <functional>
#include <memory>

#include "core/TsAst.h"
#include "core/XmlIO.h"

namespace TsToC {

QString nativeName(const QString &name);
namespace {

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

struct Sym {
    QString expr;               // the C expression for its value, or for the handle of an array
    bool array = false;
    bool global = false;
    int length = 0;             // arrays
};

struct Fn {
    QString name;
    QStringList params;
    const Ts::Stmt *ast = nullptr;
};

struct Builtin { const char *name; int args; };
const Builtin kBuiltins[] = {
    { "get", 2 }, { "set", 3 }, { "find", 1 }, { "begin", 0 }, { "text", 0 }, { "append", 2 }, { "remove", 1 }, { "call", 2 },
    { "log", 1 }, { "navigate", 1 }, { "back", 0 }, { "animate", 4 }, { "after", 2 }, { "every", 2 }, { "cancel", 1 } };

const Builtin *builtin(const QString &n)
{
    for (const Builtin &b : kBuiltins)
        if (n == QLatin1String(b.name)) return &b;
    return nullptr;
}

class Screen {
public:
    Screen(const QString &name, const QList<ElementId> &ids, Result &r, QSet<QString> &natives)
        : m_name(name), m_sid(cIdent(name)), m_r(r), m_natives(natives)
    {
        for (const ElementId &e : ids) {
            m_ids.insert(e.id);
            m_tags.insert(e.id, e.tag);
        }
        m_idList = ids;
    }

    void addSource(const ScriptSource &s)
    {
        auto p = std::make_unique<Ts::Program>();
        QList<Ts::Error> found;
        if (!Ts::parse(s.text, p.get(), &found)) {
            bool onlyExport = true;
            for (const Ts::Error &err : found) {
                m_r.errors << QStringLiteral("%1:%2: %3").arg(s.file).arg(err.line + s.firstLine - 1).arg(err.message);
                onlyExport = onlyExport && err.exportOnly;
            }
            // A statement that is only refused by the C export leaves the rest of the script whole, so
            // the check goes on and reports what else is wrong. Any other mistake could make the
            // rest meaningless (a function that didn't parse, for one), so it stops here.
            if (!onlyExport) { m_fatal = true; return; }
        }
        m_sources.push_back(s);
        m_programs.push_back(std::move(p));
    }

    void compile()
    {
        if (m_fatal) return;
        const auto before = m_r.errors.size();
        collect();
        if (m_r.errors.size() != before) return;
        QString funcs;
        for (size_t i = 0; i < m_programs.size(); ++i) {
            m_src = &m_sources[i];
            m_definedHere.clear();
            for (const auto &st : m_programs[i]->statements)
                if (st->kind == Ts::Stmt::Kind::Func) funcs += emitFunction(st->name, st->params, st->body);
        }
        // The body of each `on` is a function of its own.
        for (const OnItem &o : m_ons) {
            m_src = &m_sources[o.source];
            funcs += emitFunction(m_onNames.value(o.stmt), o.stmt->params, o.stmt->body);
        }
        QString init;
        for (size_t i = 0; i < m_programs.size(); ++i) {
            m_src = &m_sources[i];
            init += emitInit(*m_programs[i]);
        }
        checkScopes();
        m_funcCode = funcs;
        m_initCode = init;
    }

    // ---- the pieces of ui_script.c

    QString code() const
    {
        QString c;
        c += QStringLiteral("/* ---- screen \"%1\" */\n\n").arg(m_name);
        c += QStringLiteral("static const char k_pool_%1[] =\n").arg(m_sid);
        if (m_pool.isEmpty()) c += QStringLiteral("    \"\";\n\n");
        else {
            for (const QString &s : m_poolList) c += QStringLiteral("    %1 \"\\0\"\n").arg(cString(s));
            c += QStringLiteral("    ;\n\n");
        }
        for (const QString &g : m_globalDecls) c += g + QLatin1Char('\n');
        if (!m_globalDecls.isEmpty()) c += QLatin1Char('\n');
        for (const QString &n : m_fnOrder) c += QStringLiteral("static muis_val f_%1_%2(%3);\n").arg(m_sid, cIdent(n), prototype(m_fns[n].params.size()));
        for (const QString &b : m_bindFns) c += QStringLiteral("static muis_val %1(void);\n").arg(b);
        c += QLatin1Char('\n') + m_funcCode + m_bindCode;
        for (const QString &n : m_fnOrder) {
            const Fn &f = m_fns[n];
            if (f.params.size() > 2) continue;
            QStringList args;
            for (int i = 0; i < f.params.size(); ++i) args << (i == 0 ? QStringLiteral("a") : QStringLiteral("b"));
            c += QStringLiteral("static void w_%1_%2(muis_val a, muis_val b)\n{\n    (void)a; (void)b;\n    (void)f_%1_%2(%3);\n}\n\n").arg(m_sid, cIdent(n), args.join(QStringLiteral(", ")));
        }
        c += QStringLiteral("static const muis_entry_t k_funcs_%1[] = {\n").arg(m_sid);
        for (const QString &n : m_fnOrder) {
            const Fn &f = m_fns[n];
            c += QStringLiteral("    { %1, %2, %3 },\n").arg(cString(n)).arg(f.params.size())
                     .arg(f.params.size() > 2 ? QStringLiteral("0") : QStringLiteral("w_%1_%2").arg(m_sid, cIdent(n)));
        }
        c += QStringLiteral("    { 0, 0, 0 }\n};\n\n");
        c += QStringLiteral("static const muis_id_t k_ids_%1[] = {\n").arg(m_sid);
        for (const ElementId &e : m_idList) c += QStringLiteral("    { %1, &%2 },\n").arg(cString(e.id), e.symbol);
        c += QStringLiteral("    { 0, 0 }\n};\n\n");
        c += QStringLiteral("static void init_%1(void)\n{\n").arg(m_sid);
        c += m_initTemps + m_initCode;
        c += QStringLiteral("}\n\n");
        c += QStringLiteral("const muis_script_t %1 = { k_pool_%2, sizeof k_pool_%2, k_funcs_%2, k_ids_%2, init_%2 };\n\n").arg(scriptSymbol(m_name), m_sid);
        return c;
    }

    const QString &name() const { return m_name; }

    QHash<QString, int> functions() const
    {
        QHash<QString, int> out;
        for (const QString &n : m_fnOrder)
            if (!n.startsWith(QLatin1String("_0on"))) out.insert(n, int(m_fns[n].params.size()));     // an `on` body isn't one a script names
        return out;
    }

    int onCount() const { return int(m_ons.size()); }
    int bindCount() const { return int(m_bindFns.size()); }
    const QList<Template> &templates() const { return m_templates; }
    const QList<ElementId> &templateIds() const { return m_templateIds; }

private:
    static QString prototype(int n)
    {
        if (n == 0) return QStringLiteral("void");
        QStringList p;
        for (int i = 0; i < n; ++i) p << QStringLiteral("muis_val");
        return p.join(QStringLiteral(", "));
    }

    void error(int line, const QString &m)
    {
        m_r.errors << QStringLiteral("%1:%2: %3").arg(m_src ? m_src->file : QString()).arg(line + (m_src ? m_src->firstLine - 1 : 0)).arg(m);
    }
    void warn(int line, const QString &m)
    {
        m_r.warnings << QStringLiteral("%1:%2: %3").arg(m_src ? m_src->file : QString()).arg(line + (m_src ? m_src->firstLine - 1 : 0)).arg(m);
    }

    // ---- first pass: the functions and the global names

    void collect()
    {
        for (size_t i = 0; i < m_programs.size(); ++i) {
            m_src = &m_sources[i];
            for (const auto &st : m_programs[i]->statements) {
                if (st->kind == Ts::Stmt::Kind::Func) {
                    if (m_fns.contains(st->name) || builtin(st->name)) {
                        error(st->line, QObject::tr("The name “%1” is already used.").arg(st->name));
                        continue;
                    }
                    Fn f;
                    f.name = st->name;
                    f.params = st->params;
                    f.ast = st.get();
                    m_fns.insert(st->name, f);
                    m_fnOrder << st->name;
                    nestedFuncs(st->body);
                } else if (st->kind == Ts::Stmt::Kind::Var) {
                    declareGlobal(st->name, false, 0, st->line);
                } else if (st->kind == Ts::Stmt::Kind::ArrayDef) {
                    if (!st->index || st->index->kind != Ts::Expr::Kind::Number) { error(st->line, QObject::tr("An array's length must be a number, so that Studio knows its size.")); continue; }
                    declareGlobal(st->name, true, int(st->index->number), st->line);
                } else {
                    nestedFuncs(st->body);
                    nestedFuncs(st->other);
                }
                findOns(*st, i);
            }
        }
    }

    // Gives the body of each `on` a function name. The name starts with an underscore and a digit,
    // which a script can't write, and nothing else in the script can call it.
    void findOns(const Ts::Stmt &st, size_t source)
    {
        if (st.kind == Ts::Stmt::Kind::On) {
            const QString fn = QStringLiteral("_0on%1").arg(m_ons.size() + 1);
            m_onNames.insert(&st, fn);
            m_ons.push_back({ &st, source });
            Fn f;
            f.name = fn;
            f.params = st.params;
            f.ast = &st;
            m_fns.insert(fn, f);
            m_fnOrder << fn;
        }
        scanTemplates(st.target.get());
        scanTemplates(st.index.get());
        scanTemplates(st.cond.get());
        for (const auto &v : st.values) scanTemplates(v.get());
        for (const auto &c : st.body) findOns(*c, source);
        for (const auto &c : st.other) findOns(*c, source);
    }

    void nestedFuncs(const Ts::Block &b)
    {
        for (const auto &st : b) {
            if (st->kind == Ts::Stmt::Kind::Func) error(st->line, QObject::tr("A function can only be declared at the top level of a script."));
            nestedFuncs(st->body);
            nestedFuncs(st->other);
        }
    }

    void declareGlobal(const QString &name, bool array, int length, int line)
    {
        if (m_fns.contains(name) || builtin(name)) { error(line, QObject::tr("The name “%1” is already used.").arg(name)); return; }
        auto it = m_globals.find(name);
        if (it != m_globals.end()) {
            if (it->array != array) error(line, QObject::tr("“%1” is both a variable and an array.").arg(name));
            else if (array) error(line, QObject::tr("The array “%1” is declared twice.").arg(name));
            return;
        }
        Sym s;
        s.global = true;
        s.array = array;
        s.length = length;
        if (array) {
            s.expr = QStringLiteral("((muis_val)ga_%1_%2)").arg(m_sid, cIdent(name));
            m_globalDecls << QStringLiteral("static muis_val ga_%1_%2[%3];").arg(m_sid, cIdent(name)).arg(length + 1);
        } else {
            s.expr = QStringLiteral("g_%1_%2").arg(m_sid, cIdent(name));
            m_globalDecls << QStringLiteral("static muis_val %1;").arg(s.expr);
        }
        m_globals.insert(name, s);
    }

    // ---- scopes

    void push() { m_scopes.append(QHash<QString, Sym>()); }
    void pop() { m_scopes.removeLast(); }
    Sym *local(const QString &name)
    {
        for (int i = m_scopes.size() - 1; i >= 0; --i) {
            auto it = m_scopes[i].find(name);
            if (it != m_scopes[i].end()) return &it.value();
        }
        return nullptr;
    }
    Sym *declareLocal(const QString &name, bool array, int length)
    {
        m_allLocals[m_ctx].insert(name);
        Sym s;
        s.array = array;
        s.length = length;
        s.expr = QStringLiteral("l_%1_%2").arg(cIdent(name)).arg(m_serial++);
        m_scopes.last().insert(name, s);
        return &m_scopes.last()[name];
    }

    QString temp() { return QStringLiteral("t%1").arg(m_temps++); }
    QString temps() const
    {
        if (!m_temps) return {};
        QStringList n;
        for (int i = 0; i < m_temps; ++i) n << QStringLiteral("t%1").arg(i);
        return QStringLiteral("    muis_val %1;\n").arg(n.join(QStringLiteral(", ")));
    }

    // The XML of a template, for add() (isAdd) or append(), or an empty string after an error.
    // Studio turns the text into a C function, so the script has to write it out as a string.
    bool templateText(const Ts::Expr *x, bool isAdd, const QString &what, QString *out)
    {
        if (!x || x->kind != Ts::Expr::Kind::String) {
            error(m_curLine, QObject::tr("The template of %1 isn't supported in exported C code unless it is a string that the script writes out, because Studio turns the XML into C. To change a part of it, put the part in a variable, and set it after you add the element.").arg(what));
            return false;
        }
        QString xml = x->text;
        if (isAdd) {
            static const QRegularExpression slot(QStringLiteral("\\$[1-9]"));
            if (xml.contains(slot)) {
                error(m_curLine, QObject::tr("A $1 to $9 slot in the template of add() isn't supported in exported C code, because it can't fill a slot at run time. Put the part in a variable, and set it after you add the element."));
                return false;
            }
            xml.replace(QStringLiteral("$$"), QStringLiteral("$"));
        }
        *out = xml;
        return true;
    }

    QString templateFor(const Ts::Expr *x, bool isAdd, const QString &what)
    {
        QString xml;
        if (!templateText(x, isAdd, what, &xml)) return {};
        for (const Template &t : m_templates)
            if (t.xml == xml) return t.symbol;
        Template t;
        t.screen = m_name;
        t.symbol = QStringLiteral("ui_tpl_%1_%2").arg(m_sid).arg(m_templates.size() + 1);
        t.xml = xml;
        t.line = x->line;
        m_templates.append(t);
        m_r.features << QStringLiteral("dyn");
        return t.symbol;
    }

    // Finds the add() and append() calls of an expression, so that the ids that their templates
    // create are known before any code that uses them.
    void scanTemplates(const Ts::Expr *e)
    {
        if (!e) return;
        using K = Ts::Expr::Kind;
        const Ts::Expr *tpl = nullptr;
        bool isAdd = false;
        if (e->kind == K::Call && e->text == QLatin1String("append") && e->args.size() == 2) tpl = e->args[1].get();
        if (e->kind == K::Method && e->text == QLatin1String("add") && e->args.size() == 1) { tpl = e->args[0].get(); isAdd = true; }
        if (tpl && tpl->kind == K::String) {
            QString xml = tpl->text;
            if (isAdd) xml.replace(QStringLiteral("$$"), QStringLiteral("$"));
            XmlResult r = XmlIO::parse(QStringLiteral("<mui>") + xml + QStringLiteral("</mui>"));
            if (r.ok()) {
                std::function<void(const Node *)> walk = [&](const Node *n) {
                    for (const Node *c : n->children) {
                        if (!c->isElement()) continue;
                        const QString id = c->attr(QStringLiteral("id"));
                        if (!id.isEmpty() && !m_ids.contains(id)) {
                            m_ids.insert(id);
                            m_tags.insert(id, c->tag);
                            ElementId eid{ id, QStringLiteral("ui_%1_%2").arg(m_sid, cIdent(id)), c->tag };
                            m_idList.append(eid);
                            m_templateIds.append(eid);
                        }
                        walk(c);
                    }
                };
                walk(r.root.get());
            }
        }
        scanTemplates(e->a.get());
        scanTemplates(e->b.get());
        for (const auto &a : e->args) scanTemplates(a.get());
    }

    // True for the name `store`, when no variable, element, or function of the script has that name.
    bool isStore(const Ts::Expr *e)
    {
        return e && e->kind == Ts::Expr::Kind::Name && e->text == QLatin1String("store") && !local(e->text) &&
               !m_globals.contains(e->text) && !m_ids.contains(e->text) && !m_fns.contains(e->text);
    }

    // The runtime reads a name of at most 23 characters after `store.`.
    bool storeKey(const QString &key, int line)
    {
        if (key.size() <= 23) return true;
        error(line, QObject::tr("A store key has at most 23 characters, and “%1” has %2.").arg(key).arg(key.size()));
        return false;
    }

    QString poolRef(const QString &s)
    {
        auto it = m_pool.find(s);
        if (it == m_pool.end()) {
            int at = 0;
            for (const QString &p : m_poolList) at += p.toUtf8().size() + 1;
            it = m_pool.insert(s, at);
            m_poolList << s;
        }
        return QStringLiteral("((muis_val)(k_pool_%1 + %2))").arg(m_sid).arg(it.value());
    }

    static bool hasCall(const Ts::Expr *e)
    {
        if (!e) return false;
        using K = Ts::Expr::Kind;
        if (e->kind == K::Call || e->kind == K::Method || e->kind == K::Member || e->kind == K::Name) {
            if (e->kind == K::Call || e->kind == K::Method) return true;
        }
        if (hasCall(e->a.get()) || hasCall(e->b.get())) return true;
        for (const auto &a : e->args)
            if (hasCall(a.get())) return true;
        return false;
    }

    // ---- expressions

    QString num(qint64 v) const
    {
        if (v >= 0 && v < 2147483648LL) return QString::number(v);
        return QStringLiteral("((muis_val)%1LL)").arg(v);
    }

    QString name(const Ts::Expr *e)
    {
        const QString &n = e->text;
        if (Sym *l = local(n)) return l->expr;
        auto g = m_globals.find(n);
        if (g != m_globals.end()) { noteFree(n); noteVar(); return g->expr; }
        if (n == QLatin1String("CLICK")) return QStringLiteral("0");
        if (n == QLatin1String("CHANGE")) return QStringLiteral("1");
        if (n == QLatin1String("SUBMIT")) return QStringLiteral("2");
        if (m_ids.contains(n)) { noteFree(n); return QStringLiteral("muis_elem(%1)").arg(cString(n)); }
        if (m_fns.contains(n)) { error(e->line, QObject::tr("“%1” is a function. Call it with parentheses.").arg(n)); return QStringLiteral("0"); }
        if (n == QLatin1String("store")) { error(e->line, QObject::tr("“store” needs a key. Write store.name, or store.get(\"key\", default).")); return QStringLiteral("0"); }
        if (m_inBind) {
            for (const auto &scope : m_bindOuter)
                if (scope.contains(n)) {
                    error(e->line, QObject::tr("A binding sees the global variables and the elements, and not the locals of a function. “%1” is a local.").arg(n));
                    return QStringLiteral("0");
                }
        }
        // Maybe it belongs to a caller. Decide when every function is known.
        m_unresolved.append({ n, e->line, m_ctx, m_src });
        return QStringLiteral("0");
    }

    // A binding that reads a variable runs again after any script code runs.
    void noteVar() { if (m_inBind) m_bindVars = true; }

    void noteFree(const QString &n)
    {
        if (m_ctx != QLatin1String("<init>")) m_free[m_ctx].append({ n, m_curLine, m_ctx, m_src });
    }

    QString expr(const Ts::Expr *e)
    {
        using K = Ts::Expr::Kind;
        m_curLine = e->line;
        switch (e->kind) {
        case K::Number: return num(e->number);
        case K::String: return poolRef(e->text);
        case K::Name: return name(e);
        case K::Unary: {
            const QString a = expr(e->a.get());
            return e->text == QLatin1String("-") ? QStringLiteral("(0 - (%1))").arg(a) : QStringLiteral("((%1) == 0)").arg(a);
        }
        case K::Binary: {
            static const QHash<QString, QString> direct = { { "+", "+" }, { "-", "-" }, { "*", "*" }, { "&", "&" }, { "|", "|" }, { "^", "^" },
                { "=", "==" }, { "<>", "!=" }, { "<", "<" }, { "<=", "<=" }, { ">", ">" }, { ">=", ">=" } };
            static const QHash<QString, QString> func = { { "/", "muis_div" }, { "%", "muis_mod" }, { "<<", "muis_shl" }, { ">>", "muis_shr" } };
            QString a, b, pre;
            if (hasCall(e->a.get()) && hasCall(e->b.get())) {
                const QString ta = temp(), tb = temp();
                a = ta; b = tb;
                pre = QStringLiteral("%1 = %2, %3 = %4, ").arg(ta, expr(e->a.get()), tb, expr(e->b.get()));
            } else {
                a = expr(e->a.get());
                b = expr(e->b.get());
            }
            const QString body = direct.contains(e->text) ? QStringLiteral("((%1) %2 (%3))").arg(a, direct[e->text], b)
                                                         : QStringLiteral("%1(%2, %3)").arg(func[e->text], a, b);
            return pre.isEmpty() ? body : QStringLiteral("(%1%2)").arg(pre, body);
        }
        case K::Index: {
            Sym *s = arraySym(e->text, e->line);
            return QStringLiteral("muis_aget((muis_val *)%1, %2)").arg(s ? s->expr : QStringLiteral("0"), expr(e->a.get()));
        }
        case K::Member:
            if (isStore(e->a.get())) {
                if (!storeKey(e->text, e->line)) return QStringLiteral("0");
                m_r.features << QStringLiteral("store");
                noteVar();
                return QStringLiteral("muis_store_get(%1)").arg(cString(e->text));
            }
            return QStringLiteral("muis_mget(%1, %2)").arg(expr(e->a.get()), cString(e->text));
        case K::Method: return method(e);
        case K::Call: return call(e);
        }
        return QStringLiteral("0");
    }

    Sym *arraySym(const QString &n, int line)
    {
        Sym *s = local(n);
        if (!s) {
            auto g = m_globals.find(n);
            if (g != m_globals.end()) { s = &g.value(); noteFree(n); noteVar(); }
        }
        if (!s) { error(line, QObject::tr("“%1” isn't an array.").arg(n)); return nullptr; }
        if (!s->array) { error(line, QObject::tr("“%1” isn't an array. Declare it with “array %1[length]”.").arg(n)); return nullptr; }
        return s;
    }

    // Arguments in order. When more than one has a call in it, each goes in a
    // temporary first, because C doesn't say which argument it evaluates first.
    QPair<QString, QStringList> args(const std::vector<Ts::ExprPtr> &list)
    {
        int calls = 0;
        for (const auto &a : list) calls += hasCall(a.get()) ? 1 : 0;
        QStringList out;
        if (list.size() < 2 || calls == 0) {
            for (const auto &a : list) out << expr(a.get());
            return { QString(), out };
        }
        QString pre;
        for (const auto &a : list) {
            const QString t = temp();
            pre += QStringLiteral("%1 = %2, ").arg(t, expr(a.get()));
            out << t;
        }
        return { pre, out };
    }

    static QString wrap(const QString &pre, const QString &body) { return pre.isEmpty() ? body : QStringLiteral("(%1%2)").arg(pre, body); }

    QString method(const Ts::Expr *e)
    {
        static const QSet<QString> ok = { "show", "hide", "enable", "disable", "animate" };
        if (isStore(e->a.get())) {
            if (e->text != QLatin1String("get") || e->args.size() != 2) {
                error(e->line, QObject::tr("The store has one method: store.get(\"key\", default)."));
                return QStringLiteral("0");
            }
            m_r.features << QStringLiteral("store");
            noteVar();
            auto a = args(e->args);
            return wrap(a.first, QStringLiteral("muis_store_get_or(%1, %2)").arg(a.second[0], a.second[1]));
        }
        if (e->text == QLatin1String("add")) {
            if (e->args.size() != 1) {
                error(e->line, QObject::tr("add() takes one argument, the template."));
                return QStringLiteral("0");
            }
            const QString sym = templateFor(e->args[0].get(), true, QStringLiteral("add()"));
            if (sym.isEmpty()) return QStringLiteral("0");
            return QStringLiteral("muis_add(%1, %2)").arg(expr(e->a.get()), sym);
        }
        if (e->text == QLatin1String("remove") || e->text == QLatin1String("clear")) {
            if (!e->args.empty()) { error(e->line, QObject::tr("%1() takes no arguments.").arg(e->text)); return QStringLiteral("0"); }
            m_r.features << QStringLiteral("dyn");
            return QStringLiteral("muis_%1(%2)").arg(e->text, expr(e->a.get()));
        }
        if (!ok.contains(e->text)) {
            error(e->line, QObject::tr("The method “%1” isn't supported in exported C code yet. It needs the XML runtime.").arg(e->text));
            return QStringLiteral("0");
        }
        if (e->text == QLatin1String("animate")) m_r.features << QStringLiteral("anim");
        const QString base = expr(e->a.get());
        auto a = args(e->args);
        const QString arr = a.second.isEmpty() ? QStringLiteral("0") : QStringLiteral("(const muis_val[]){ %1 }").arg(a.second.join(QStringLiteral(", ")));
        return wrap(a.first, QStringLiteral("muis_method(%1, %2, %3, %4)").arg(base, cString(e->text)).arg(a.second.size()).arg(arr));
    }

    QString call(const Ts::Expr *e)
    {
        const QString &n = e->text;
        const Builtin *b = builtin(n);
        if (b) {
            if (int(e->args.size()) != b->args) {
                error(e->line, QObject::tr("%1() takes %2 arguments.").arg(n).arg(b->args));
                return QStringLiteral("0");
            }
            if (n == QLatin1String("append")) {
                const QString sym = templateFor(e->args[1].get(), false, QStringLiteral("append()"));
                if (sym.isEmpty()) return QStringLiteral("0");
                return QStringLiteral("muis_append(%1, %2)").arg(expr(e->args[0].get()), sym);
            }
            if (n == QLatin1String("remove")) {
                m_r.features << QStringLiteral("dyn");
                return QStringLiteral("muis_remove(%1)").arg(expr(e->args[0].get()));
            }
            if (n == QLatin1String("call")) {
                const Ts::Expr *f = e->args[0].get();
                static const QRegularExpression ok(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
                if (f->kind != Ts::Expr::Kind::String || !ok.match(f->text).hasMatch()) {
                    error(e->line, QObject::tr("The first argument of call() must be the name of a C function, in quotes, so that Studio can declare it."));
                    return QStringLiteral("0");
                }
                m_natives.insert(f->text);
                m_r.features << QStringLiteral("natives");
                return QStringLiteral("((muis_val)%1(muis_argtext(%2)))").arg(nativeName(f->text), expr(e->args[1].get()));
            }
            if (n == QLatin1String("navigate") || n == QLatin1String("back")) m_r.features << QStringLiteral("nav");
            if (n == QLatin1String("after") || n == QLatin1String("every") || n == QLatin1String("cancel")) m_r.features << QStringLiteral("timers");
            if (n == QLatin1String("animate")) m_r.features << QStringLiteral("anim");
            auto a = args(e->args);
            QString body;
            if (n == QLatin1String("after") || n == QLatin1String("every"))
                body = QStringLiteral("muis_timer(%1, %2, %3)").arg(a.second[0], n == QLatin1String("every") ? "1" : "0", a.second[1]);
            else
                body = QStringLiteral("muis_%1(%2)").arg(n, a.second.join(QStringLiteral(", ")));
            return wrap(a.first, body);
        }
        auto f = m_fns.find(n);
        if (f == m_fns.end()) {
            error(e->line, QObject::tr("“%1” isn't a function.").arg(n));
            return QStringLiteral("0");
        }
        if (int(e->args.size()) != f->params.size()) {
            error(e->line, QObject::tr("%1() takes %2 arguments, and this call has %3.").arg(n).arg(f->params.size()).arg(e->args.size()));
            return QStringLiteral("0");
        }
        if (m_ctx == QLatin1String("<init>") && !m_definedHere.contains(n))
            error(e->line, QObject::tr("The function “%1” is defined further down. A script can call a function only after the script has defined it.").arg(n));
        m_calls[m_ctx].insert(n);
        noteVar();                          // the function may read a variable
        auto a = args(e->args);
        return wrap(a.first, QStringLiteral("f_%1_%2(%3)").arg(m_sid, cIdent(n), a.second.join(QStringLiteral(", "))));
    }

    // ---- statements

    QString ind() const { return QString(m_depth * 4, QLatin1Char(' ')); }

    QString statement(const Ts::Stmt *s)
    {
        using K = Ts::Stmt::Kind;
        m_curLine = s->line;
        switch (s->kind) {
        case K::Func:
            if (m_ctx == QLatin1String("<init>")) m_definedHere.insert(s->name);
            return {};
        case K::Var: {
            const QString init = expr(s->values[0].get());
            if (m_scopes.size() == 1 && m_ctx == QLatin1String("<init>")) {      // a global
                auto g = m_globals.find(s->name);
                if (g == m_globals.end() || g->array) return {};
                return QStringLiteral("%1%2 = %3;\n").arg(ind(), g->expr, init);
            }
            if (m_scopes.last().contains(s->name)) return QStringLiteral("%1%2 = %3;\n").arg(ind(), m_scopes.last()[s->name].expr, init);
            Sym *l = declareLocal(s->name, false, 0);
            return QStringLiteral("%1muis_val %2 = %3;\n").arg(ind(), l->expr, init);
        }
        case K::On: {
            // The runtime can't attach a handler to a dialog: `on` gives a member error. The dialog's own
            // handler is the attribute onchoice.
            if (s->target->kind == Ts::Expr::Kind::Name && !local(s->target->text) && !m_globals.contains(s->target->text) &&
                m_tags.value(s->target->text) == QLatin1String("dialog")) {
                error(s->line, QObject::tr("“on” can't attach to the dialog “%1”. The runtime refuses it. Name a function in the attribute onchoice instead.").arg(s->target->text));
                return {};
            }
            m_r.features << QStringLiteral("on");
            const int ev = s->name == QLatin1String("click") ? 0 : s->name == QLatin1String("change") ? 1 : 2;
            return QStringLiteral("%1(void)muis_on(%2, %3, %4);\n").arg(ind(), expr(s->target.get())).arg(ev).arg(cString(m_onNames.value(s)));
        }
        case K::Bind: return bindStatement(s);
        case K::ArrayDef: return arrayDef(s);
        case K::ArrayRef: {
            Sym *l = local(s->name);
            if (!l) { error(s->line, QObject::tr("“array %1” needs a parameter or an array named “%1”.").arg(s->name)); return {}; }
            l->array = true;
            return {};
        }
        case K::Assign: return assign(s);
        case K::MemberSet: {
            if (isStore(s->target.get())) {
                if (!storeKey(s->name, s->line)) return {};
                m_r.features << QStringLiteral("store");
                return QStringLiteral("%1(void)muis_store_set(%2, %3);\n").arg(ind(), cString(s->name), expr(s->values[0].get()));
            }
            const QString base = expr(s->target.get());
            return QStringLiteral("%1(void)muis_mset(%2, %3, %4);\n").arg(ind(), base, cString(s->name), expr(s->values[0].get()));
        }
        case K::Expr: return QStringLiteral("%1(void)%2;\n").arg(ind(), expr(s->values[0].get()));
        case K::If: {
            QString out = QStringLiteral("%1if (%2) {\n").arg(ind(), expr(s->cond.get()));
            out += blockCode(s->body);
            if (!s->other.empty()) out += ind() + QStringLiteral("} else {\n") + blockCode(s->other);
            return out + ind() + QStringLiteral("}\n");
        }
        case K::While: {
            QString out = QStringLiteral("%1while (%2) {\n").arg(ind(), expr(s->cond.get()));
            out += blockCode(s->body);
            return out + ind() + QStringLiteral("}\n");
        }
        case K::Print: {
            m_r.features << QStringLiteral("print");
            QString out;
            for (const auto &v : s->values) {
                if (v->kind == Ts::Expr::Kind::String) out += QStringLiteral("%1muis_pstr(%2);\n").arg(ind(), cString(v->text));
                else out += QStringLiteral("%1muis_pnum(%2);\n").arg(ind(), expr(v.get()));
            }
            return out + ind() + QStringLiteral("muis_pnl();\n");
        }
        case K::Return: {
            const QString v = expr(s->values[0].get());
            if (m_ctx == QLatin1String("<init>")) return QStringLiteral("%1(void)%2;\n%1return;\n").arg(ind(), v);
            return QStringLiteral("%1return %2;\n").arg(ind(), v);
        }
        }
        return {};
    }

    // `bind el.member = expression`. The expression becomes a function that has no locals, because it runs
    // later, when something that it reads has changed.
    QString bindStatement(const Ts::Stmt *s)
    {
        m_r.features << QStringLiteral("bind");
        const QString target = expr(s->target.get());
        const QString fn = QStringLiteral("b_%1_%2").arg(m_sid).arg(m_bindFns.size() + 1);
        const QString savedCtx = m_ctx;
        const auto savedScopes = m_scopes;
        const int savedTemps = m_temps, savedDepth = m_depth;
        m_bindOuter = m_scopes;
        m_ctx = QStringLiteral("_0bind%1").arg(m_bindFns.size() + 1);
        m_scopes.clear();
        push();
        m_temps = 0;
        m_depth = 1;
        m_inBind = true;
        m_bindVars = false;
        const QString body = expr(s->values[0].get());
        const bool vars = m_bindVars;
        m_inBind = false;
        pop();
        const QString tmp = temps();
        m_ctx = savedCtx;
        m_scopes = savedScopes;
        m_temps = savedTemps;
        m_depth = savedDepth;
        m_bindFns << fn;
        m_bindCode += QStringLiteral("static muis_val %1(void)\n{\n%2    return %3;\n}\n\n").arg(fn, tmp, body);
        return QStringLiteral("%1(void)muis_bind(%2, %3, %4, %5);\n").arg(ind(), target, cString(s->name), fn).arg(vars ? 1 : 0);
    }

    QString blockCode(const Ts::Block &b)
    {
        ++m_depth;
        push();
        QString out;
        for (const auto &st : b) out += statement(st.get());
        pop();
        --m_depth;
        return out;
    }

    QString arrayDef(const Ts::Stmt *s)
    {
        if (!s->index || s->index->kind != Ts::Expr::Kind::Number) {
            error(s->line, QObject::tr("An array's length must be a number, so that Studio knows its size."));
            return {};
        }
        const int len = int(s->index->number);
        if (len < 0 || len > 4096) { error(s->line, QObject::tr("An array holds 0 to 4096 values.")); return {}; }
        if (int(s->values.size()) > len) { error(s->line, QObject::tr("The array has %1 places, and %2 values.").arg(len).arg(s->values.size())); return {}; }
        QString handle, out;
        if (m_scopes.size() == 1 && m_ctx == QLatin1String("<init>")) {
            auto g = m_globals.find(s->name);
            if (g == m_globals.end()) return {};
            handle = g->expr;
            out += QStringLiteral("%1muis_ainit((muis_val *)%2, %3);\n").arg(ind(), handle).arg(len);
        } else {
            Sym *l = declareLocal(s->name, true, len);
            const QString store = QStringLiteral("s%1").arg(m_serial++);
            out += QStringLiteral("%1muis_val %2[%3];\n%1muis_val %4 = (muis_val)%2;\n%1muis_ainit((muis_val *)%4, %5);\n").arg(ind(), store).arg(len + 1).arg(l->expr).arg(len);
            handle = l->expr;
        }
        for (size_t i = 0; i < s->values.size(); ++i)
            out += QStringLiteral("%1muis_aset((muis_val *)%2, %3, %4);\n").arg(ind(), handle).arg(i).arg(expr(s->values[i].get()));
        return out;
    }

    QString assign(const Ts::Stmt *s)
    {
        if (s->index || (local(s->name) && local(s->name)->array) || (!local(s->name) && m_globals.contains(s->name) && m_globals[s->name].array)) {
            Sym *a = arraySym(s->name, s->line);
            if (!a) return {};
            QString out = QStringLiteral("%1{\n").arg(ind());
            ++m_depth;
            const QString ix = QStringLiteral("ix%1").arg(m_serial++);
            out += QStringLiteral("%1muis_val %2 = %3;\n").arg(ind(), ix, s->index ? expr(s->index.get()) : QStringLiteral("0"));
            for (size_t i = 0; i < s->values.size(); ++i)
                out += QStringLiteral("%1muis_aset((muis_val *)%2, %3 + %4, %5);\n").arg(ind(), a->expr, ix).arg(i).arg(expr(s->values[i].get()));
            --m_depth;
            return out + ind() + QStringLiteral("}\n");
        }
        if (s->values.size() != 1) { error(s->line, QObject::tr("“%1” holds one value. Only an array takes a list.").arg(s->name)); return {}; }
        const QString v = expr(s->values[0].get());
        if (Sym *l = local(s->name)) return QStringLiteral("%1%2 = %3;\n").arg(ind(), l->expr, v);
        auto g = m_globals.find(s->name);
        if (g != m_globals.end()) { noteFree(s->name); return QStringLiteral("%1%2 = %3;\n").arg(ind(), g->expr, v); }
        if (s->name == QLatin1String("CLICK") || s->name == QLatin1String("CHANGE") || s->name == QLatin1String("SUBMIT")) {
            error(s->line, QObject::tr("“%1” is a constant.").arg(s->name));
            return {};
        }
        m_unresolved.append({ s->name, s->line, m_ctx, m_src });
        return {};
    }

    QString emitFunction(const QString &fname, const QStringList &fparams, const Ts::Block &fbody)
    {
        m_ctx = fname;
        m_scopes.clear();
        m_temps = 0;
        m_depth = 1;
        push();
        QStringList params;
        for (const QString &p : fparams) {
            Sym *l = declareLocal(p, false, 0);
            params << QStringLiteral("muis_val %1").arg(l->expr);
        }
        push();
        QString body;
        for (const auto &st : fbody) body += statement(st.get());
        pop();
        pop();
        return QStringLiteral("static muis_val f_%1_%2(%3)\n{\n%4%5    return 0;\n}\n\n")
            .arg(m_sid, cIdent(fname), params.isEmpty() ? QStringLiteral("void") : params.join(QStringLiteral(", ")), temps(), body);
    }

    QString emitInit(const Ts::Program &p)
    {
        m_ctx = QStringLiteral("<init>");
        m_scopes.clear();
        m_temps = 0;
        m_depth = 1;
        push();
        QString body;
        for (const auto &st : p.statements) body += statement(st.get());
        pop();
        m_initTemps = temps();
        return body;
    }

    // ---- dynamic scope
    //
    // The runtime lets a function see the variables of its caller. C can't, so
    // Studio refuses a script that depends on it.

    void checkScopes()
    {
        // who calls whom, directly or not
        QHash<QString, QSet<QString>> callers;
        for (auto it = m_calls.begin(); it != m_calls.end(); ++it)
            for (const QString &callee : it.value()) callers[callee].insert(it.key());
        auto reach = [&](const QString &f) {
            QSet<QString> seen;
            QStringList todo = { f };
            while (!todo.isEmpty()) {
                const QString x = todo.takeLast();
                for (const QString &c : callers.value(x))
                    if (!seen.contains(c)) { seen.insert(c); todo << c; }
            }
            return seen;
        };
        for (auto it = m_free.begin(); it != m_free.end(); ++it) {
            const QSet<QString> who = reach(it.key());
            for (const FreeRef &r : it.value())
                for (const QString &g : who)
                    if (g != it.key() && m_allLocals.value(g).contains(r.name)) {
                        m_src = r.source;
                        error(r.line, QObject::tr("In “%1”, the name “%2” could mean the variable “%2” in “%3”, which calls it. The runtime lets a function see its caller's variables, and C code can't. Pass the value as an argument.").arg(it.key(), r.name, g == QLatin1String("<init>") ? QObject::tr("the script") : g));
                }
        }
        for (const FreeRef &r : m_unresolved) {
            m_src = r.source;
            bool callerLocal = false;
            for (const QString &g : reach(r.ctx)) callerLocal = callerLocal || m_allLocals.value(g).contains(r.name);
            if (callerLocal)
                error(r.line, QObject::tr("“%1” belongs to a function that calls this one. The runtime lets a function see its caller's variables, and C code can't. Pass the value as an argument.").arg(r.name));
            else
                error(r.line, QObject::tr("“%1” isn't a variable, a function, or an element of this screen.").arg(r.name));
        }
    }

    // A name that a function uses and doesn't declare.
    struct FreeRef { QString name; int line; QString ctx; const ScriptSource *source; };

    QString m_name, m_sid;
    Result &m_r;
    QSet<QString> &m_natives;
    QSet<QString> m_ids;
    QHash<QString, QString> m_tags;
    QList<ElementId> m_idList;
    std::vector<ScriptSource> m_sources;
    bool m_fatal = false;
    std::vector<std::unique_ptr<Ts::Program>> m_programs;
    const ScriptSource *m_src = nullptr;

    QHash<QString, Fn> m_fns;
    QStringList m_fnOrder;
    QList<Template> m_templates;
    QList<ElementId> m_templateIds;
    QStringList m_bindFns;                  // the names of the binding functions
    QString m_bindCode;                     // their code
    bool m_inBind = false, m_bindVars = false;
    QList<QHash<QString, Sym>> m_bindOuter;  // the scopes around a `bind`, to say which local it used
    struct OnItem { const Ts::Stmt *stmt; size_t source; };
    std::vector<OnItem> m_ons;
    QHash<const Ts::Stmt *, QString> m_onNames;
    QHash<QString, Sym> m_globals;
    QStringList m_globalDecls;
    QList<QHash<QString, Sym>> m_scopes;
    QSet<QString> m_definedHere;

    QHash<QString, int> m_pool;
    QStringList m_poolList;

    QString m_ctx;
    int m_temps = 0, m_depth = 1, m_serial = 0, m_curLine = 0;
    QHash<QString, QSet<QString>> m_calls;
    QHash<QString, QSet<QString>> m_allLocals;
    QHash<QString, QList<FreeRef>> m_free;       // by function
    QList<FreeRef> m_unresolved;
    QString m_funcCode, m_initCode, m_initTemps;
};

}  // namespace

QString cIdent(const QString &name)
{
    QString out;
    for (QChar c : name) out += (c.isLetterOrNumber() && c.unicode() < 128) ? c : QLatin1Char('_');
    if (out.isEmpty() || out[0].isDigit()) out.prepend(QLatin1Char('_'));
    return out;
}

QString scriptSymbol(const QString &screen) { return QStringLiteral("ui_script_%1").arg(cIdent(screen)); }
QString nativeName(const QString &name) { return QStringLiteral("ui_native_%1").arg(cIdent(name)); }

Result generate(const QList<ScriptSource> &sources, const QStringList &screens, const QHash<QString, QList<ElementId>> &ids)
{
    Result r;
    QSet<QString> natives;
    std::vector<std::unique_ptr<Screen>> list;
    QHash<QString, Screen *> byName;
    for (const QString &s : screens) {
        list.push_back(std::make_unique<Screen>(s, ids.value(s), r, natives));
        byName.insert(s, list.back().get());
    }
    for (const ScriptSource &src : sources) {
        Screen *s = byName.value(src.screen);
        if (!s) { r.errors << QStringLiteral("%1: %2").arg(src.file, QObject::tr("The screen “%1” doesn't exist.").arg(src.screen)); continue; }
        s->addSource(src);
    }
    for (auto &s : list) s->compile();
    if (!r.errors.isEmpty()) return r;

    r.header = QStringLiteral("/* Generated by mUI Studio. Don't edit this file. */\n#ifndef UI_SCRIPT_H\n#define UI_SCRIPT_H\n\n#include \"muis.h\"\n\n");
    r.code = QStringLiteral("/* Generated by mUI Studio. Don't edit this file. */\n#include \"ui_script.h\"\n#include \"ui.h\"\n\n");
    QString bodies;
    for (auto &s : list) {
        r.header += QStringLiteral("extern const muis_script_t %1;\n").arg(scriptSymbol(s->name()));
        for (const Template &t : s->templates()) {
            r.header += QStringLiteral("bool %1(mui_obj_t *parent);\n").arg(t.symbol);
            r.templates.append(t);
        }
        r.templateIds.insert(s->name(), s->templateIds());
        bodies += s->code();
    }
    QStringList sorted(natives.begin(), natives.end());
    sorted.sort();
    r.natives = sorted;
    // Declared here too, because a call without a declaration is an error in GCC 14.
    for (const QString &n : sorted) r.code += QStringLiteral("int32_t %1(const char *argument);\n").arg(nativeName(n));
    r.code += bodies;
    r.header += QStringLiteral("\n#endif\n");
    for (auto &s : list) {
        r.functions.insert(s->name(), s->functions());
        r.onHandlers = qMax(r.onHandlers, s->onCount());
        r.bindings = qMax(r.bindings, s->bindCount());
    }
    r.ok = true;
    return r;
}

}  // namespace TsToC
