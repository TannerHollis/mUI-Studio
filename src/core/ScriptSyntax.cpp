#include "core/ScriptSyntax.h"

#include <QHash>

extern "C" {
#include "mui/mui_rt_lang.h"
}

namespace ScriptSyntax {
namespace {

struct Words {
    QSet<QString> keywords, functions, methods, constants;
    Words()
    {
        for (size_t i = 0; auto *k = mui_rt_lang_keyword(i); ++i) keywords.insert(QString::fromUtf8(k->name));
        for (size_t i = 0; auto *f = mui_rt_lang_function(i); ++i) functions.insert(QString::fromUtf8(f->name));
        for (size_t i = 0; auto *m = mui_rt_lang_method(i); ++i) methods.insert(QString::fromUtf8(m->name));
        for (size_t i = 0; auto *e = mui_rt_lang_event(i); ++i)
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

QList<Span> highlightTypedLine(const QString &s, const QSet<QString> &ids, bool &inComment)
{
    static const QSet<QString> keywords{ "int", "float", "bool", "char", "void", "const", "static", "persist", "struct", "board",
                                         "event", "if", "else", "while", "for", "do", "switch", "case", "default", "break",
                                         "continue", "return", "bind", "true", "false", "NULL", "label", "button", "checkbox",
                                         "toggle", "slider", "progress", "textfield", "panel", "image", "tabview", "dialog",
                                         "listbox", "scrollview",
                                         "combobox", "roller", "radio", "textarea", "arc", "spinner",
                                         "scrollbar", "tooltip", "chart" };
    static const QSet<QString> calls{ "print", "len", "parse_int", "strlen", "strcmp", "strcpy", "strcat", "format", "after", "every",
                                      "cancel", "navigate", "back", "find", "event_source", "event_stop",
                                      "asset", "asset_size", "asset_read", "asset_text", "asset_u8", "asset_i8", "asset_u16", "asset_i16",
                                      "asset_i32" };
    static const QSet<QString> methods{ "remove", "clear", "append", "add", "animate" };
    QList<Span> out;
    const int n = int(s.size());
    int i = 0;
    while (i < n) {
        if (inComment) {
            const int end = int(s.indexOf(QLatin1String("*/"), i));
            const int stop = end < 0 ? n : end + 2;
            out.append({ i, stop - i, Kind::Comment });
            inComment = end < 0;
            i = stop;
            continue;
        }
        const QChar c = s[i], next = i + 1 < n ? s[i + 1] : QChar();
        if (c == QLatin1Char('/') && next == QLatin1Char('/')) {
            out.append({ i, n - i, Kind::Comment });
            break;
        }
        if (c == QLatin1Char('/') && next == QLatin1Char('*')) {
            const int end = int(s.indexOf(QLatin1String("*/"), i + 2));
            const int stop = end < 0 ? n : end + 2;
            out.append({ i, stop - i, Kind::Comment });
            inComment = end < 0;
            i = stop;
            continue;
        }
        if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
            int j = i + 1;
            while (j < n && s[j] != c) j += s[j] == QLatin1Char('\\') ? 2 : 1;
            j = qMin(j + 1, n);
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
            const QString before = s.left(i).trimmed();
            if (before.endsWith(QLatin1Char('.')) || before.endsWith(QLatin1String("->")))
                out.append({ i, j - i, call && methods.contains(w) ? Kind::Builtin : Kind::Member });
            else if (keywords.contains(w)) out.append({ i, j - i, Kind::Keyword });
            else if (call && calls.contains(w)) out.append({ i, j - i, Kind::Builtin });
            else if (ids.contains(w)) out.append({ i, j - i, Kind::Element });
            i = j;
            continue;
        }
        ++i;
    }
    return out;
}

}  // namespace ScriptSyntax
