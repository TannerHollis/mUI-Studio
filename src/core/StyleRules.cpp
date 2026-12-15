#include "core/StyleRules.h"

#include <QSet>

#include "core/Document.h"
#include "mgui/mg_rt_schema.h"

namespace StyleRules {

namespace {

constexpr int kMaxDecls = 8;            // MG_RT_RULE_DECLS: the runtime keeps this many in one rule
constexpr int kMaxHits = 8;             // and this many matching rules for one element and one pass

int lineOf(const QString &text, int pos)
{
    return 1 + int(text.left(pos).count(QLatin1Char('\n')));
}

}  // namespace

QStringList properties()
{
    QStringList out;
    for (size_t i = 0; i < mg_rt_schema_count(); ++i) {
        const mg_rt_schema_row_t *r = mg_rt_schema_at(i);
        if (r->kind == MG_RT_SCHEMA_RULE) out << QString::fromLatin1(r->name);
    }
    return out;
}

QList<Rule> parse(const QString &text)
{
    QList<Rule> out;
    int p = 0;
    while (p < text.size()) {
        const int open = text.indexOf(QLatin1Char('{'), p);
        const int close = open < 0 ? -1 : text.indexOf(QLatin1Char('}'), open);
        if (close < 0) break;
        QList<QPair<QString, QString>> decls;
        for (const QString &part : text.mid(open + 1, close - open - 1).split(QLatin1Char(';'))) {
            if (decls.size() >= kMaxDecls) break;
            const int colon = part.indexOf(QLatin1Char(':'));
            if (colon < 0) continue;
            const QString k = part.left(colon).trimmed(), v = part.mid(colon + 1).trimmed();
            if (!k.isEmpty()) decls.append({ k, v });
        }
        int start = p;
        for (const QString &sel : text.mid(p, open - p).split(QLatin1Char(','))) {
            const QString s = sel.trimmed();
            if (!s.isEmpty()) {
                Rule r;
                r.selector = s;
                r.decls = decls;
                r.line = lineOf(text, start + (sel.size() - sel.trimmed().size() > 0 ? sel.indexOf(s) : 0));
                out.append(r);
            }
            start += sel.size() + 1;
        }
        p = close + 1;
    }
    return out;
}

QList<Problem> check(const QString &text, const QStringList &tags)
{
    QList<Problem> out;
    const QStringList allowed = properties();
    int p = 0;
    while (p < text.size()) {
        const int open = text.indexOf(QLatin1Char('{'), p);
        const QString head = open < 0 ? text.mid(p) : text.mid(p, open - p);
        const int firstChar = [&] { int i = 0; while (i < head.size() && head[i].isSpace()) ++i; return i; }();
        if (open < 0) {
            if (!head.trimmed().isEmpty()) out.append({ lineOf(text, p + firstChar), QObject::tr("This rule has no { }, so the runtime skips it.") });
            break;
        }
        const int close = text.indexOf(QLatin1Char('}'), open);
        if (close < 0) {
            out.append({ lineOf(text, p + firstChar), QObject::tr("This rule is missing its }, so the runtime skips it.") });
            break;
        }
        for (const QString &sel : head.split(QLatin1Char(','))) {
            const QString s = sel.trimmed();
            if (s.isEmpty()) {
                out.append({ lineOf(text, p + firstChar), QObject::tr("This rule has an empty selector.") });
            } else if (s.startsWith(QLatin1Char('.'))) {
                if (s.size() == 1 || s.contains(QLatin1Char(' ')) || s.indexOf(QLatin1Char('.'), 1) >= 0)
                    out.append({ lineOf(text, p + firstChar), QObject::tr("“%1” isn't a class name. Use a name such as .danger.").arg(s) });
            } else if (!tags.contains(s)) {
                out.append({ lineOf(text, p + firstChar), QObject::tr("“%1” isn't a tag. A selector is a tag name or a .class.").arg(s) });
            }
        }
        QStringList parts = text.mid(open + 1, close - open - 1).split(QLatin1Char(';'));
        int decls = 0, at = open + 1;
        for (const QString &part : parts) {
            const int colon = part.indexOf(QLatin1Char(':'));
            const QString k = colon < 0 ? QString() : part.left(colon).trimmed();
            const int ln = lineOf(text, at + (part.size() - part.trimmed().size() > 0 ? qMax(0, part.indexOf(part.trimmed())) : 0));
            if (!part.trimmed().isEmpty()) {
                if (colon < 0) {
                    out.append({ ln, QObject::tr("“%1” needs a colon, as in radius: 4.").arg(part.trimmed()) });
                } else {
                    if (++decls > kMaxDecls)
                        out.append({ ln, QObject::tr("A rule keeps %1 declarations, and the runtime ignores this one.").arg(kMaxDecls) });
                    if (!allowed.contains(k))
                        out.append({ ln, QObject::tr("A rule can't set “%1”. It can set %2.").arg(k, allowed.join(QStringLiteral(", "))) });
                }
            }
            at += part.size() + 1;
        }
        p = close + 1;
    }
    return out;
}

QString valueFor(const QList<Rule> &rules, const QString &tag, const QString &classes, const QString &key)
{
    const QStringList names = classes.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    // The class rules come first and the tag rules last, and in each the later rule wins. The runtime keeps the last
    // few matches of a pass, and the first declaration of a key in a rule wins.
    for (int pass = 0; pass < 2; ++pass) {
        QList<const Rule *> hit;
        for (const Rule &r : rules) {
            const bool match = pass == 0 ? (r.selector.startsWith(QLatin1Char('.')) && names.contains(r.selector.mid(1)))
                                         : (!r.selector.startsWith(QLatin1Char('.')) && r.selector == tag);
            if (!match) continue;
            if (hit.size() == kMaxHits) hit.removeFirst();
            hit.append(&r);
        }
        for (int h = int(hit.size()) - 1; h >= 0; --h)
            for (const auto &d : hit[h]->decls)
                if (d.first == key) return d.second;
    }
    return {};
}

void fold(Node *root)
{
    QList<Rule> rules;
    std::function<void(Node *)> gather = [&](Node *n) {
        if (n->isElement() && n->tag == QLatin1String("style")) rules += parse(n->text);
        for (Node *c : n->children) gather(c);
    };
    gather(root);
    const QStringList keys = properties();
    std::function<void(Node *)> apply = [&](Node *n) {
        if (n->isElement() && n->tag != QLatin1String("style")) {
            const QString classes = n->attr(QStringLiteral("class"));
            for (const QString &k : keys) {
                if (n->has(k)) continue;                    // an attribute on the element beats every rule
                const QString v = valueFor(rules, n->tag, classes, k);
                if (!v.isEmpty()) n->attrs.append({ k, v, false });
            }
            n->attrs.removeIf([](const Attr &a) { return a.name == QLatin1String("class"); });
        }
        for (int i = int(n->children.size()) - 1; i >= 0; --i) {
            Node *c = n->children[i];
            if (c->isElement() && c->tag == QLatin1String("style")) {
                n->children.removeAt(i);
                delete c;
            } else {
                apply(c);
            }
        }
    };
    apply(root);
}

}  // namespace StyleRules
