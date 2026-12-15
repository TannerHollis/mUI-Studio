#include "core/ScriptSyntax.h"

#include <QHash>

extern "C" {
#include "mgui/mg_rt_lang.h"
}

namespace ScriptSyntax {
namespace {

struct Words {
    QSet<QString> keywords, functions, methods, constants;
    Words()
    {
        for (size_t i = 0; auto *k = mg_rt_lang_keyword(i); ++i) keywords.insert(QString::fromUtf8(k->name));
        for (size_t i = 0; auto *f = mg_rt_lang_function(i); ++i) functions.insert(QString::fromUtf8(f->name));
        for (size_t i = 0; auto *m = mg_rt_lang_method(i); ++i) methods.insert(QString::fromUtf8(m->name));
        for (size_t i = 0; auto *e = mg_rt_lang_event(i); ++i)
            if (e->constant) constants.insert(QString::fromUtf8(e->constant));
    }
};

const Words &words()
{
    static const Words w;
    return w;
}

bool isStart(QChar c) { return c.isLetter() || c == QLatin1Char('_'); }
bool isPart(QChar c) { return c.isLetterOrNumber() || c == QLatin1Char('_'); }

}  // namespace

bool isKeyword(const QString &w) { return words().keywords.contains(w); }
bool isFunction(const QString &w) { return words().functions.contains(w); }
bool isMethod(const QString &w) { return words().methods.contains(w); }
bool isEventConstant(const QString &w) { return words().constants.contains(w); }

QList<Span> highlightLine(const QString &s, const QSet<QString> &ids)
{
    QList<Span> out;
    const int n = int(s.size());
    int i = 0;
    while (i < n) {
        const QChar c = s[i];
        if (c == QLatin1Char('#')) {
            out.append({ i, n - i, Kind::Comment });
            break;
        }
        if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
            // A string has no escapes. One that isn't closed runs to the end of the line.
            int j = i + 1;
            while (j < n && s[j] != c) ++j;
            if (j < n) ++j;
            out.append({ i, j - i, Kind::String });
            i = j;
            continue;
        }
        if (c.isDigit()) {
            int j = i + 1;
            while (j < n && (isPart(s[j]) || s[j] == QLatin1Char('.'))) ++j;
            out.append({ i, j - i, Kind::Number });
            i = j;
            continue;
        }
        if (isStart(c)) {
            int j = i + 1;
            while (j < n && isPart(s[j])) ++j;
            const QString w = s.mid(i, j - i);
            int p = j;
            while (p < n && s[p] == QLatin1Char(' ')) ++p;
            const bool call = p < n && s[p] == QLatin1Char('(');
            int b = i - 1;
            while (b >= 0 && s[b] == QLatin1Char(' ')) --b;
            const bool afterDot = b >= 0 && s[b] == QLatin1Char('.');
            if (afterDot) {
                if (call && isMethod(w)) out.append({ i, j - i, Kind::Builtin });
                else out.append({ i, j - i, Kind::Member });
            } else if (isKeyword(w)) {
                out.append({ i, j - i, Kind::Keyword });
            } else if ((call && isFunction(w)) || isEventConstant(w)) {
                out.append({ i, j - i, Kind::Builtin });
            } else if (ids.contains(w)) {
                out.append({ i, j - i, Kind::Element });
            }
            i = j;
            continue;
        }
        ++i;
    }
    return out;
}

}  // namespace ScriptSyntax
