// The syntax tree of Elk, the small JavaScript subset that mgui scripts use.
#pragma once

#include <QList>
#include <QStringList>
#include <vector>
#include <QString>
#include <memory>

namespace Elk {

struct Expr;
using ExprPtr = std::unique_ptr<Expr>;

struct Expr {
    enum class Kind { Number, String, Bool, Null, Undefined, Ident, Unary, Binary, Logical, Ternary, Call, Assign, IncDec };
    Kind kind = Kind::Undefined;
    int line = 0;
    double number = 0;
    QString text;           // a string, an identifier, an operator, or a callee
    bool flag = false;      // Bool: the value. IncDec: prefix.
    ExprPtr a, b, c;        // operands. Ternary: a ? b : c.
    std::vector<ExprPtr> args;  // Call
};

struct Stmt;
using StmtPtr = std::unique_ptr<Stmt>;

struct VarDecl {
    QString name;
    ExprPtr init;           // may be null
    int line = 0;
};

struct Stmt {
    enum class Kind { Let, Expr, If, For, Block, Return, Break, Continue, Empty };
    Kind kind = Kind::Empty;
    int line = 0;
    std::vector<VarDecl> vars;  // Let
    ExprPtr expr;           // Expr, Return, If and For condition
    StmtPtr init, update;   // For: the loop's first and last parts (Let or Expr statements)
    StmtPtr body, other;    // If: body and else. For: body.
    std::vector<StmtPtr> list;  // Block
};

struct Function {
    QString name;
    QStringList params;
    StmtPtr body;           // a Block
    int line = 0;
};

// The top level of one <script>: functions declared with
// `let name = function(...) {...};`, and every other statement in order.
struct Program {
    std::vector<std::unique_ptr<Function>> functions;
    std::vector<StmtPtr> statements;
};

struct Error {
    int line = 0;
    QString message;
};

// Parses a script. On failure, returns false and fills `error`.
bool parse(const QString &source, Program *program, Error *error);

}  // namespace Elk
