#include "core/ElkAst.h"

#include <QObject>
#include <QSet>

namespace Elk {
namespace {

struct Token {
    enum Type { End, Number, String, Ident, Punct } type = End;
    QString text;
    double number = 0;
    int line = 1;
};

struct Failure { int line; QString message; };

class Lexer {
public:
    explicit Lexer(const QString &s) : m_s(s) {}

    QList<Token> run()
    {
        QList<Token> out;
        for (;;) {
            skip();
            Token t;
            t.line = m_line;
            if (m_i >= m_s.size()) { out.append(t); return out; }
            const QChar c = m_s[m_i];
            if (c.isDigit() || (c == '.' && m_i + 1 < m_s.size() && m_s[m_i + 1].isDigit())) {
                number(t);
            } else if (c.isLetter() || c == '_' || c == '$') {
                int j = m_i;
                while (j < m_s.size() && (m_s[j].isLetterOrNumber() || m_s[j] == '_' || m_s[j] == '$')) ++j;
                t.type = Token::Ident;
                t.text = m_s.mid(m_i, j - m_i);
                m_i = j;
            } else if (c == '"' || c == '\'') {
                string(t, c);
            } else {
                punct(t);
            }
            out.append(t);
        }
    }

private:
    void skip()
    {
        while (m_i < m_s.size()) {
            const QChar c = m_s[m_i];
            if (c == '\n') { ++m_line; ++m_i; }
            else if (c.isSpace()) ++m_i;
            else if (c == '/' && m_i + 1 < m_s.size() && m_s[m_i + 1] == '/') {
                while (m_i < m_s.size() && m_s[m_i] != '\n') ++m_i;
            } else if (c == '/' && m_i + 1 < m_s.size() && m_s[m_i + 1] == '*') {
                m_i += 2;
                while (m_i + 1 < m_s.size() && !(m_s[m_i] == '*' && m_s[m_i + 1] == '/')) { if (m_s[m_i] == '\n') ++m_line; ++m_i; }
                if (m_i + 1 >= m_s.size()) throw Failure{ m_line, QObject::tr("A comment is never closed.") };
                m_i += 2;
            } else break;
        }
    }

    void number(Token &t)
    {
        t.type = Token::Number;
        int j = m_i;
        if (m_s[j] == '0' && j + 1 < m_s.size() && (m_s[j + 1] == 'x' || m_s[j + 1] == 'X')) {
            j += 2;
            while (j < m_s.size() && (m_s[j].isDigit() || (m_s[j].toLower() >= 'a' && m_s[j].toLower() <= 'f'))) ++j;
            bool ok = false;
            t.number = double(m_s.mid(m_i + 2, j - m_i - 2).toULongLong(&ok, 16));
            if (!ok) throw Failure{ m_line, QObject::tr("A hexadecimal number has no digits.") };
        } else {
            while (j < m_s.size() && (m_s[j].isDigit() || m_s[j] == '.')) ++j;
            if (j < m_s.size() && (m_s[j] == 'e' || m_s[j] == 'E')) {
                ++j;
                if (j < m_s.size() && (m_s[j] == '+' || m_s[j] == '-')) ++j;
                while (j < m_s.size() && m_s[j].isDigit()) ++j;
            }
            bool ok = false;
            t.number = m_s.mid(m_i, j - m_i).toDouble(&ok);
            if (!ok) throw Failure{ m_line, QObject::tr("“%1” isn't a number.").arg(m_s.mid(m_i, j - m_i)) };
        }
        t.text = m_s.mid(m_i, j - m_i);
        m_i = j;
    }

    void string(Token &t, QChar quote)
    {
        t.type = Token::String;
        ++m_i;
        QString v;
        while (m_i < m_s.size() && m_s[m_i] != quote) {
            QChar c = m_s[m_i++];
            if (c == '\n') throw Failure{ m_line, QObject::tr("A string runs past the end of its line.") };
            if (c == '\\' && m_i < m_s.size()) {
                const QChar e = m_s[m_i++];
                switch (e.unicode()) {
                case 'n': v += '\n'; break;
                case 't': v += '\t'; break;
                case 'r': v += '\r'; break;
                case '0': v += QChar(0); break;
                default: v += e;
                }
            } else {
                v += c;
            }
        }
        if (m_i >= m_s.size()) throw Failure{ m_line, QObject::tr("A string is never closed.") };
        ++m_i;
        t.text = v;
    }

    void punct(Token &t)
    {
        static const char *const ops[] = { ">>>=", "===", "!==", "<<=", ">>=", ">>>", "&&", "||", "<=", ">=", "<<", ">>", "++", "--",
                                           "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "==", "!=", "**" };
        t.type = Token::Punct;
        for (const char *op : ops) {
            if (m_s.mid(m_i, int(strlen(op))) == QLatin1String(op)) {
                t.text = QLatin1String(op);
                m_i += int(strlen(op));
                return;
            }
        }
        const QChar c = m_s[m_i];
        if (QStringLiteral("(){};,?:.+-*/%&|^~!<>=[]").contains(c)) { t.text = QString(c); ++m_i; return; }
        throw Failure{ m_line, QObject::tr("An unexpected character: %1").arg(c) };
    }

    const QString &m_s;
    int m_i = 0, m_line = 1;
};

class Parser {
public:
    explicit Parser(QList<Token> t) : m_t(std::move(t)) {}

    void program(Program *p)
    {
        while (cur().type != Token::End) {
            if (isLetFunction()) p->functions.push_back(functionDecl());
            else p->statements.push_back(statement());
        }
    }

private:
    const Token &cur() const { return m_t[m_p]; }
    const Token &peek(int n = 1) const { return m_t[qMin(m_p + n, int(m_t.size()) - 1)]; }
    bool isP(const char *s) const { return cur().type == Token::Punct && cur().text == QLatin1String(s); }
    bool isK(const char *s) const { return cur().type == Token::Ident && cur().text == QLatin1String(s); }
    bool accept(const char *s) { if (isP(s)) { ++m_p; return true; } return false; }
    [[noreturn]] void fail(const QString &m) const { throw Failure{ cur().line, m }; }
    void expect(const char *s)
    {
        if (!accept(s)) fail(QObject::tr("Expected “%1”, but found “%2”.").arg(s, cur().type == Token::End ? QObject::tr("the end") : cur().text));
    }
    void semicolon()
    {
        if (!accept(";")) fail(QObject::tr("Every statement in Elk ends with a semicolon."));
    }
    QString ident()
    {
        if (cur().type != Token::Ident || reserved().contains(cur().text)) fail(QObject::tr("Expected a name."));
        return m_t[m_p++].text;
    }
    static const QSet<QString> &reserved()
    {
        static const QSet<QString> r = { "let", "function", "if", "else", "for", "return", "break", "continue", "true", "false",
                                         "null", "undefined", "typeof", "var", "const", "while", "do", "new", "this", "class", "switch" };
        return r;
    }

    bool isLetFunction() const
    {
        return isK("let") && peek().type == Token::Ident && peek(2).type == Token::Punct && peek(2).text == "=" &&
               peek(3).type == Token::Ident && peek(3).text == "function";
    }

    std::unique_ptr<Function> functionDecl()
    {
        auto f = std::make_unique<Function>();
        f->line = cur().line;
        ++m_p;                      // let
        f->name = ident();
        expect("=");
        ++m_p;                      // function
        expect("(");
        while (!isP(")")) {
            f->params << ident();
            if (!accept(",")) break;
        }
        expect(")");
        f->body = block();
        accept(";");                // the semicolon after `let f = function() {};`
        return f;
    }

    StmtPtr block()
    {
        auto s = std::make_unique<Stmt>();
        s->kind = Stmt::Kind::Block;
        s->line = cur().line;
        expect("{");
        while (!isP("}")) {
            if (cur().type == Token::End) fail(QObject::tr("A block is never closed."));
            if (isLetFunction()) fail(QObject::tr("A function can't be declared inside another function. Elk has no closures."));
            s->list.push_back(statement());
        }
        expect("}");
        return s;
    }

    StmtPtr statement()
    {
        auto s = std::make_unique<Stmt>();
        s->line = cur().line;
        if (isP("{")) return block();
        if (accept(";")) { s->kind = Stmt::Kind::Empty; return s; }
        if (isK("let")) { auto l = letStatement(); semicolon(); return l; }
        if (isK("var") || isK("const")) fail(QObject::tr("Elk has no “%1”. Use “let”.").arg(cur().text));
        if (isK("while") || isK("do")) fail(QObject::tr("Elk has no “%1” loops. Use “for”.").arg(cur().text));
        if (isK("function")) fail(QObject::tr("Write “let name = function() {};” in Elk."));
        if (isK("if")) {
            ++m_p;
            s->kind = Stmt::Kind::If;
            expect("(");
            s->expr = expression();
            expect(")");
            s->body = statement();
            if (isK("else")) { ++m_p; s->other = statement(); }
            return s;
        }
        if (isK("for")) {
            ++m_p;
            s->kind = Stmt::Kind::For;
            expect("(");
            if (isK("let")) s->init = letStatement();
            else if (!isP(";")) s->init = exprStatement();
            semicolon();
            if (!isP(";")) s->expr = expression();
            semicolon();
            if (!isP(")")) s->update = exprStatement();
            expect(")");
            s->body = statement();
            return s;
        }
        if (isK("return")) {
            ++m_p;
            s->kind = Stmt::Kind::Return;
            if (!isP(";")) s->expr = expression();
            semicolon();
            return s;
        }
        if (isK("break")) { ++m_p; s->kind = Stmt::Kind::Break; semicolon(); return s; }
        if (isK("continue")) { ++m_p; s->kind = Stmt::Kind::Continue; semicolon(); return s; }
        auto e = exprStatement();
        semicolon();
        return e;
    }

    StmtPtr letStatement()
    {
        auto s = std::make_unique<Stmt>();
        s->kind = Stmt::Kind::Let;
        s->line = cur().line;
        ++m_p;
        do {
            VarDecl d;
            d.line = cur().line;
            d.name = ident();
            if (accept("=")) d.init = expression();
            s->vars.push_back(std::move(d));
        } while (accept(","));
        return s;
    }

    StmtPtr exprStatement()
    {
        auto s = std::make_unique<Stmt>();
        s->kind = Stmt::Kind::Expr;
        s->line = cur().line;
        s->expr = expression();
        return s;
    }

    ExprPtr make(Expr::Kind k, int line)
    {
        auto e = std::make_unique<Expr>();
        e->kind = k;
        e->line = line;
        return e;
    }

    ExprPtr expression() { return assignment(); }

    ExprPtr assignment()
    {
        ExprPtr left = ternary();
        static const char *const ops[] = { "=", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<=", ">>=", ">>>=" };
        for (const char *op : ops) {
            if (isP(op)) {
                const int line = cur().line;
                if (left->kind != Expr::Kind::Ident) fail(QObject::tr("Only a variable can be assigned to. Elk has no objects or arrays."));
                ++m_p;
                auto e = make(Expr::Kind::Assign, line);
                e->text = QLatin1String(op);
                e->a = std::move(left);
                e->b = assignment();
                return e;
            }
        }
        return left;
    }

    ExprPtr ternary()
    {
        ExprPtr c = logicalOr();
        if (isP("?")) {
            const int line = cur().line;
            ++m_p;
            auto e = make(Expr::Kind::Ternary, line);
            e->a = std::move(c);
            e->b = assignment();
            expect(":");
            e->c = assignment();
            return e;
        }
        return c;
    }

    // One precedence level of left-associative binary operators.
    ExprPtr level(int n)
    {
        static const QList<QStringList> levels = {
            { "||" }, { "&&" }, { "|" }, { "^" }, { "&" }, { "===", "!==", "==", "!=" }, { "<", "<=", ">", ">=" },
            { "<<", ">>", ">>>" }, { "+", "-" }, { "*", "/", "%" } };
        if (n >= levels.size()) return unary();
        ExprPtr left = level(n + 1);
        for (;;) {
            QString found;
            if (cur().type == Token::Punct)
                for (const QString &op : levels[n])
                    if (cur().text == op) found = op;
            if (found.isEmpty()) return left;
            const int line = cur().line;
            if (found == "==" || found == "!=") fail(QObject::tr("Elk has no “%1”. Use “%1=”.").arg(found));
            ++m_p;
            auto e = make(found == "&&" || found == "||" ? Expr::Kind::Logical : Expr::Kind::Binary, line);
            e->text = found;
            e->a = std::move(left);
            e->b = level(n + 1);
            left = std::move(e);
        }
    }
    ExprPtr logicalOr() { return level(0); }

    ExprPtr unary()
    {
        const int line = cur().line;
        if (cur().type == Token::Punct && (cur().text == "!" || cur().text == "-" || cur().text == "+" || cur().text == "~")) {
            auto e = make(Expr::Kind::Unary, line);
            e->text = m_t[m_p++].text;
            e->a = unary();
            return e;
        }
        if (isK("typeof")) {
            ++m_p;
            auto e = make(Expr::Kind::Unary, line);
            e->text = "typeof";
            e->a = unary();
            return e;
        }
        if (isP("++") || isP("--")) {
            auto e = make(Expr::Kind::IncDec, line);
            e->text = m_t[m_p++].text;
            e->flag = true;
            e->a = unary();
            if (e->a->kind != Expr::Kind::Ident) fail(QObject::tr("Only a variable can be incremented."));
            return e;
        }
        return postfix();
    }

    ExprPtr postfix()
    {
        ExprPtr e = primary();
        for (;;) {
            const int line = cur().line;
            if (isP("(")) {
                if (e->kind != Expr::Kind::Ident) fail(QObject::tr("Only a function's name can be called."));
                ++m_p;
                auto c = make(Expr::Kind::Call, line);
                c->text = e->text;
                while (!isP(")")) {
                    c->args.push_back(assignment());
                    if (!accept(",")) break;
                }
                expect(")");
                e = std::move(c);
            } else if (isP("++") || isP("--")) {
                if (e->kind != Expr::Kind::Ident) fail(QObject::tr("Only a variable can be incremented."));
                auto i = make(Expr::Kind::IncDec, line);
                i->text = m_t[m_p++].text;
                i->a = std::move(e);
                e = std::move(i);
            } else if (isP(".") || isP("[")) {
                fail(QObject::tr("Objects and arrays aren't supported in exported C code. Use get() and set() for elements."));
            } else {
                return e;
            }
        }
    }

    ExprPtr primary()
    {
        const Token &t = cur();
        auto e = make(Expr::Kind::Undefined, t.line);
        switch (t.type) {
        case Token::Number: e->kind = Expr::Kind::Number; e->number = t.number; ++m_p; return e;
        case Token::String: e->kind = Expr::Kind::String; e->text = t.text; ++m_p; return e;
        case Token::Ident:
            if (t.text == "true" || t.text == "false") { e->kind = Expr::Kind::Bool; e->flag = t.text == "true"; ++m_p; return e; }
            if (t.text == "null") { e->kind = Expr::Kind::Null; ++m_p; return e; }
            if (t.text == "undefined") { ++m_p; return e; }
            if (t.text == "function") fail(QObject::tr("A function can only be declared as “let name = function() {};” at the top level."));
            e->kind = Expr::Kind::Ident;
            e->text = ident();
            return e;
        case Token::Punct:
            if (t.text == "(") { ++m_p; ExprPtr inner = expression(); expect(")"); return inner; }
            if (t.text == "{") fail(QObject::tr("Objects aren't supported in exported C code."));
            break;
        default: break;
        }
        fail(t.type == Token::End ? QObject::tr("The script ends in the middle of an expression.")
                                  : QObject::tr("Unexpected “%1”.").arg(t.text));
    }

    QList<Token> m_t;
    int m_p = 0;
};

}  // namespace

bool parse(const QString &source, Program *program, Error *error)
{
    try {
        Parser p(Lexer(source).run());
        p.program(program);
        return true;
    } catch (const Failure &f) {
        if (error) { error->line = f.line; error->message = f.message; }
        return false;
    }
}

}  // namespace Elk
