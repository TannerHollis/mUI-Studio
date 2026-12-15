#include <QObject>
#include <QSet>

#include "core/TsAst.h"

namespace Ts {
namespace {

struct Failure { int line; QString message; bool exportOnly = false; };

struct Token {
    enum Type { End, Newline, Number, String, Ident, Op, Punct } type = End;
    QString text;
    qint64 number = 0;
    int line = 1;
    bool braces = false;            // a string written in braces
};

// Splits a script into tokens the way the runtime does. A newline is a token,
// because it ends a statement. A string in braces keeps everything inside.
class Lexer {
public:
    Lexer(const QString &s, int firstLine) : m_s(s), m_line(firstLine) {}

    std::vector<Token> run()
    {
        std::vector<Token> out;
        for (;;) {
            while (m_i < m_s.size() && (m_s[m_i] == ' ' || m_s[m_i] == '\t' || m_s[m_i] == '\r')) ++m_i;
            Token t;
            t.line = m_line;
            if (m_i >= m_s.size()) { out.push_back(t); return out; }
            const QChar c = m_s[m_i];
            if (c == '#') {
                while (m_i < m_s.size() && m_s[m_i] != '\n') ++m_i;
                continue;
            }
            if (c == '\n' || c == ';') {
                t.type = Token::Newline;
                if (c == '\n') ++m_line;
                ++m_i;
            } else if (c.isDigit()) {
                number(t);
            } else if (c == '\'') {
                character(t);
            } else if (isAlpha(c)) {
                int j = m_i;
                while (j < m_s.size() && (isAlpha(m_s[j]) || m_s[j].isDigit() || m_s[j] == '_' || m_s[j] == ':')) ++j;
                t.type = Token::Ident;
                t.text = m_s.mid(m_i, j - m_i);
                m_i = j;
            } else if (QString("+-!/*%=<>&|^").contains(c)) {
                int j = m_i + 1;
                while (j < m_s.size() && QString("=<>&|^").contains(m_s[j])) ++j;
                t.type = Token::Op;
                t.text = m_s.mid(m_i, j - m_i);
                static const QSet<QString> ok = { "+", "-", "!", "/", "*", "%", "=", "<>", "<", "<=", ">", ">=", "&", "|", "^", ">>", "<<" };
                if (!ok.contains(t.text)) throw Failure{ m_line, QObject::tr("“%1” isn't an operator.").arg(t.text) };
                m_i = j;
            } else if (c == '{') {
                int depth = 1, j = m_i + 1;
                const int startLine = m_line;
                while (j < m_s.size() && depth > 0) {
                    if (m_s[j] == '{') ++depth;
                    else if (m_s[j] == '}') --depth;
                    if (m_s[j] == '\n') ++m_line;
                    ++j;
                }
                if (depth) throw Failure{ startLine, QObject::tr("A “{” is never closed.") };
                t.type = Token::String;
                t.braces = true;
                t.text = m_s.mid(m_i + 1, j - m_i - 2);
                m_i = j;
            } else if (c == '"') {
                int j = m_i + 1;
                while (j < m_s.size() && m_s[j] != '"' && m_s[j] != '\n') ++j;
                if (j >= m_s.size() || m_s[j] != '"') throw Failure{ m_line, QObject::tr("A string is never closed.") };
                t.type = Token::String;
                t.text = m_s.mid(m_i + 1, j - m_i - 1);
                m_i = j + 1;
            } else if (QString("(),.[]").contains(c)) {
                t.type = Token::Punct;
                t.text = QString(c);
                ++m_i;
            } else {
                throw Failure{ m_line, QObject::tr("An unexpected character: %1").arg(c) };
            }
            out.push_back(t);
        }
    }

private:
    static bool isAlpha(QChar c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

    void number(Token &t)
    {
        t.type = Token::Number;
        if (m_s[m_i] == '0' && m_i + 2 < m_s.size() && (m_s[m_i + 1] == 'x' || m_s[m_i + 1] == 'X') && isHex(m_s[m_i + 2])) {
            int j = m_i + 2;
            while (j < m_s.size() && isHex(m_s[j])) ++j;
            t.number = qint64(m_s.mid(m_i + 2, j - m_i - 2).toULongLong(nullptr, 16));
            m_i = j;
            return;
        }
        int j = m_i;
        qint64 v = 0;
        while (j < m_s.size() && m_s[j].isDigit()) { v = v * 10 + (m_s[j].unicode() - '0'); ++j; }
        t.number = v;
        m_i = j;
    }

    static bool isHex(QChar c) { return c.isDigit() || (c.toLower() >= 'a' && c.toLower() <= 'f'); }

    void character(Token &t)
    {
        t.type = Token::Number;
        int j = m_i + 1;
        if (j >= m_s.size()) throw Failure{ m_line, QObject::tr("A character is never closed.") };
        QChar ch = m_s[j++];
        if (ch == '\\' && j < m_s.size()) {
            const QChar e = m_s[j++];
            ch = e == 'n' ? QChar('\n') : e == 't' ? QChar('\t') : e == 'r' ? QChar('\r') : e;
        }
        if (j >= m_s.size() || m_s[j] != '\'') throw Failure{ m_line, QObject::tr("A character is never closed.") };
        t.number = ch.unicode();
        m_i = j + 1;
    }

    const QString &m_s;
    int m_i = 0, m_line;
};

class Parser {
public:
    Parser(std::vector<Token> t) : m_t(std::move(t)) {}

    // Collects what goes wrong instead of stopping at the first mistake. The parser skips the
    // rest of a bad statement and goes on, so one run reports every statement that fails.
    void collectInto(QList<Failure> *sink) { m_sink = sink; }

    Block block()
    {
        Block out;
        for (;;) {
            while (cur().type == Token::Newline) ++m_p;
            if (cur().type == Token::End) return out;
            if (!m_sink) {
                out.push_back(statement());
                if (cur().type != Token::Newline && cur().type != Token::End) fail(QObject::tr("A statement ends at a new line or a “;”."));
                continue;
            }
            try {
                StmtPtr s = statement();
                if (cur().type != Token::Newline && cur().type != Token::End) fail(QObject::tr("A statement ends at a new line or a “;”."));
                out.push_back(std::move(s));
            } catch (const Failure &f) {
                m_sink->append(f);
                while (cur().type != Token::Newline && cur().type != Token::End) ++m_p;
            }
        }
    }

private:
    const Token &cur() const { return m_t[m_p]; }
    const Token &peek(int n = 1) const { return m_t[qMin(m_p + n, int(m_t.size()) - 1)]; }
    bool isP(const char *s) const { return cur().type == Token::Punct && cur().text == QLatin1String(s); }
    bool isOp(const char *s) const { return cur().type == Token::Op && cur().text == QLatin1String(s); }
    bool isK(const char *s) const { return cur().type == Token::Ident && cur().text == QLatin1String(s); }
    [[noreturn]] void fail(const QString &m) const { throw Failure{ cur().line, m }; }
    void expectP(const char *s)
    {
        if (!isP(s)) fail(QObject::tr("Expected “%1”.").arg(s));
        ++m_p;
    }
    static const QSet<QString> &keywords()
    {
        static const QSet<QString> k = { "if", "else", "elseif", "while", "print", "var", "func", "return", "array", "bind", "on" };
        return k;
    }
    QString name()
    {
        if (cur().type != Token::Ident || keywords().contains(cur().text)) fail(QObject::tr("Expected a name."));
        return m_t[m_p++].text;
    }

    // A string in braces, as the body of a function, an if or a while.
    Block body()
    {
        if (cur().type != Token::String || !cur().braces) fail(QObject::tr("Expected a body in braces."));
        const Token t = m_t[m_p++];
        Parser inner(Lexer(t.text, t.line).run());
        inner.m_sink = m_sink;
        return inner.block();
    }

    ExprPtr make(Expr::Kind k, int line)
    {
        auto e = std::make_unique<Expr>();
        e->kind = k;
        e->line = line;
        return e;
    }

    // ---- statements

    StmtPtr statement()
    {
        auto s = std::make_unique<Stmt>();
        s->line = cur().line;
        if (cur().type != Token::Ident) fail(QObject::tr("A statement starts with a name or a keyword."));
        const QString word = cur().text;

        if (word == "var") {
            ++m_p;
            s->kind = Stmt::Kind::Var;
            s->name = name();
            if (!isOp("=")) fail(QObject::tr("A variable needs a value: “var name = value”."));
            ++m_p;
            s->values.push_back(expr());
            return s;
        }
        if (word == "func") {
            ++m_p;
            s->kind = Stmt::Kind::Func;
            s->name = name();
            if (isP("(")) {
                ++m_p;
                while (!isP(")")) {
                    s->params << name();
                    if (isP(",")) ++m_p;
                    else if (!isP(")")) fail(QObject::tr("Expected “,” or “)”."));
                }
                ++m_p;
            }
            if (s->params.size() > 4) fail(QObject::tr("A function takes at most 4 parameters."));
            s->body = body();
            return s;
        }
        if (word == "if") return ifStatement();
        if (word == "while") {
            ++m_p;
            s->kind = Stmt::Kind::While;
            s->cond = expr();
            s->body = body();
            return s;
        }
        if (word == "print") {
            ++m_p;
            s->kind = Stmt::Kind::Print;
            for (;;) {
                if (cur().type == Token::String) {
                    auto e = make(Expr::Kind::String, cur().line);
                    e->text = m_t[m_p++].text;
                    s->values.push_back(std::move(e));
                } else {
                    s->values.push_back(expr());
                }
                if (isP(",")) ++m_p; else break;
            }
            return s;
        }
        if (word == "return") {
            ++m_p;
            s->kind = Stmt::Kind::Return;
            s->values.push_back(expr());
            return s;
        }
        if (word == "array") {
            ++m_p;
            s->name = name();
            if (cur().type == Token::Newline || cur().type == Token::End) { s->kind = Stmt::Kind::ArrayRef; return s; }
            s->kind = Stmt::Kind::ArrayDef;
            expectP("[");
            s->index = expr();
            expectP("]");
            if (isOp("=")) { ++m_p; valueList(*s); }
            return s;
        }
        if (word == "on") {
            ++m_p;
            s->kind = Stmt::Kind::On;
            auto base = make(Expr::Kind::Name, cur().line);
            base->text = name();
            s->target = std::move(base);
            expectP(".");
            const int eventLine = cur().line;
            s->name = name();
            if (s->name != QLatin1String("click") && s->name != QLatin1String("change") && s->name != QLatin1String("submit"))
                throw Failure{ eventLine, QObject::tr("“%1” isn't an event. Use click, change, or submit.").arg(s->name) };
            s->params = { QStringLiteral("who"), QStringLiteral("event") };
            s->body = body();
            return s;
        }
        if (word == "bind") {
            ++m_p;
            s->kind = Stmt::Kind::Bind;
            auto base = make(Expr::Kind::Name, cur().line);
            base->text = name();
            s->target = std::move(base);
            expectP(".");
            s->name = name();
            if (!isOp("=")) fail(QObject::tr("Expected “=”."));
            ++m_p;
            s->values.push_back(expr());
            return s;
        }
        if (keywords().contains(word)) fail(QObject::tr("Unexpected “%1”.").arg(word));

        // A name: an assignment, an array element, a member, or a call.
        const Token &next = peek();
        if (next.type == Token::Op && next.text == "=") {
            s->kind = Stmt::Kind::Assign;
            s->name = name();
            ++m_p;
            valueList(*s);
            return s;
        }
        if (next.type == Token::Punct && next.text == "[") {
            s->kind = Stmt::Kind::Assign;
            s->name = name();
            ++m_p;
            s->index = expr();
            expectP("]");
            if (!isOp("=")) fail(QObject::tr("Expected “=”."));
            ++m_p;
            valueList(*s);
            return s;
        }
        if (next.type == Token::Punct && next.text == ".") {
            // `name.member = value`, or a method call.
            if (peek(3).type == Token::Op && peek(3).text == "=" && peek(2).type == Token::Ident) {
                s->kind = Stmt::Kind::MemberSet;
                auto base = make(Expr::Kind::Name, cur().line);
                base->text = name();
                s->target = std::move(base);
                ++m_p;
                s->name = name();
                ++m_p;
                s->values.push_back(expr());
                return s;
            }
        }
        // A call, possibly with members and methods after it.
        s->kind = Stmt::Kind::Expr;
        ExprPtr e = primary();
        if (e->kind != Expr::Kind::Call && e->kind != Expr::Kind::Method)
            fail(QObject::tr("This isn't a statement. Assign a value, or call a function."));
        s->values.push_back(std::move(e));
        return s;
    }

    void valueList(Stmt &s)
    {
        s.values.push_back(expr());
        while (isP(",")) { ++m_p; s.values.push_back(expr()); }
    }

    StmtPtr ifStatement()
    {
        auto s = std::make_unique<Stmt>();
        s->line = cur().line;
        s->kind = Stmt::Kind::If;
        ++m_p;                                  // if or elseif
        s->cond = expr();
        s->body = body();
        if (isK("else")) {
            ++m_p;
            s->other = body();
        } else if (isK("elseif")) {
            s->other.push_back(ifStatement());
        }
        return s;
    }

    // ---- expressions

    ExprPtr expr() { auto e = primary(); return level(5, std::move(e)); }

    static int levelOf(const QString &op)
    {
        if (op == "*" || op == "/" || op == "%") return 1;
        if (op == "+" || op == "-") return 2;
        if (op == "&" || op == "|" || op == "^" || op == ">>" || op == "<<") return 3;
        if (op == "=" || op == "<>" || op == "<" || op == "<=" || op == ">" || op == ">=") return 4;
        return 0;
    }
    bool isBinop() const { return cur().type == Token::Op && levelOf(cur().text) > 0; }

    ExprPtr level(int maxLevel, ExprPtr lhs)
    {
        while (isBinop()) {
            const int lv = levelOf(cur().text);
            if (lv > maxLevel) break;
            const QString op = cur().text;
            const int line = cur().line;
            ++m_p;
            ExprPtr rhs = primary();
            while (isBinop()) {
                const int next = levelOf(cur().text);
                if (lv <= next) break;
                rhs = level(next, std::move(rhs));
            }
            auto e = make(Expr::Kind::Binary, line);
            e->text = op;
            e->a = std::move(lhs);
            e->b = std::move(rhs);
            lhs = std::move(e);
        }
        return lhs;
    }

    ExprPtr primary()
    {
        ExprPtr e = primary0();
        while (isP(".")) {
            const int line = cur().line;
            ++m_p;
            if (cur().type != Token::Ident) fail(QObject::tr("Expected a member name."));
            const QString member = m_t[m_p++].text;
            if (isP("(")) {
                auto m = make(Expr::Kind::Method, line);
                m->text = member;
                m->a = std::move(e);
                callArgs(*m);
                e = std::move(m);
            } else {
                auto m = make(Expr::Kind::Member, line);
                m->text = member;
                m->a = std::move(e);
                e = std::move(m);
            }
        }
        return e;
    }

    void callArgs(Expr &call)
    {
        expectP("(");
        while (!isP(")")) {
            call.args.push_back(expr());
            if (isP(",")) ++m_p;
            else if (!isP(")")) fail(QObject::tr("Expected “,” or “)”."));
        }
        ++m_p;
    }

    ExprPtr primary0()
    {
        const Token &t = cur();
        const int line = t.line;
        if (isP("(")) {
            ++m_p;
            ExprPtr e = expr();
            expectP(")");
            return e;
        }
        if (t.type == Token::Number) {
            auto e = make(Expr::Kind::Number, line);
            e->number = t.number;
            ++m_p;
            return e;
        }
        if (t.type == Token::String) {
            auto e = make(Expr::Kind::String, line);
            e->text = t.text;
            ++m_p;
            return e;
        }
        if (t.type == Token::Ident) {
            if (keywords().contains(t.text)) fail(QObject::tr("Unexpected “%1”.").arg(t.text));
            const QString n = m_t[m_p++].text;
            if (isP("(")) {
                auto e = make(Expr::Kind::Call, line);
                e->text = n;
                callArgs(*e);
                return e;
            }
            if (isP("[")) {
                auto e = make(Expr::Kind::Index, line);
                e->text = n;
                ++m_p;
                e->a = expr();
                expectP("]");
                return e;
            }
            auto e = make(Expr::Kind::Name, line);
            e->text = n;
            return e;
        }
        if (t.type == Token::Op) {
            // A unary - or !, which takes the whole expression after it, as the runtime does.
            if (t.text == "-" || t.text == "!") {
                auto e = make(Expr::Kind::Unary, line);
                e->text = t.text;
                ++m_p;
                e->a = expr();
                return e;
            }
            fail(QObject::tr("Unexpected “%1”.").arg(t.text));
        }
        fail(t.type == Token::End || t.type == Token::Newline ? QObject::tr("The statement ends in the middle of an expression.")
                                                              : QObject::tr("Unexpected “%1”.").arg(t.text));
    }

    std::vector<Token> m_t;
    int m_p = 0;
    QList<Failure> *m_sink = nullptr;
};

}  // namespace

bool parse(const QString &source, Program *program, Error *error)
{
    QList<Error> all;
    const bool ok = parse(source, program, &all);
    if (!ok && error) *error = all.first();
    return ok;
}

bool parse(const QString &source, Program *program, QList<Error> *errors)
{
    QList<Failure> found;
    try {
        Parser p(Lexer(source, 1).run());
        p.collectInto(&found);
        program->statements = p.block();
    } catch (const Failure &f) {       // the text can't be split into tokens at all
        found.append(f);
    }
    for (const Failure &f : found) errors->append({ f.line, f.message, f.exportOnly });
    return found.isEmpty();
}

}  // namespace Ts
