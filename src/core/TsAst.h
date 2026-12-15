// The syntax tree of mgui's script language, a fork of TinyScript.
//
// The runtime reads a script as it runs it, one statement at a time. Studio
// reads the whole script first, so it can turn it into C. The tree keeps the
// quirks of the runtime's reader, so that the C does what the runtime does.
#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <memory>
#include <vector>

namespace Ts {

// The classes here are plain data with no state of their own, so build and read a tree on one thread at a time.
struct Expr;
using ExprPtr = std::unique_ptr<Expr>;

// One expression. Which fields it uses depends on `kind`.
struct Expr {
    // Name:   a variable, an array (without brackets), a constant, or an element id.
    // Index:  `text[a]`, an element of an array.
    // Call:   `text(args)`, a built-in or a script function.
    // Member: `a.text`, a property of an element.
    // Method: `a.text(args)`.
    enum class Kind { Number, String, Name, Unary, Binary, Call, Index, Member, Method };
    Kind kind = Kind::Number;
    int line = 0;
    qint64 number = 0;
    QString text;                   // a string's contents, a name, or an operator
    ExprPtr a, b;
    std::vector<ExprPtr> args;
};

struct Stmt;
using StmtPtr = std::unique_ptr<Stmt>;
using Block = std::vector<StmtPtr>;

// One statement. Which fields it uses depends on `kind`.
struct Stmt {
    // Var:       `var name = values[0]`
    // Assign:    `name = values`, or `name[index] = values` for an array
    // ArrayDef:  `array name[index] = values`
    // ArrayRef:  `array name`, which says that a parameter is an array
    // Expr:      a call that stands alone
    // MemberSet: `target.name = values[0]`
    // If:        `if cond {body} else {other}`. An `elseif` is an If inside `other`.
    // While:     `while cond {body}`
    // Print:     `print values`. A String item prints its text, and any other item prints a number.
    // Return:    `return values[0]`
    // Func:      `func name(params) {body}`
    // On:        `on target.name {body}`. `params` holds `who` and `event`, as for a function.
    // Bind:      `bind target.name = values[0]`. The expression stays a tree, so that Studio can turn it into a function.
    enum class Kind { Var, Assign, ArrayDef, ArrayRef, Expr, MemberSet, If, While, Print, Return, Func, On, Bind };
    Kind kind = Kind::Expr;
    int line = 0;
    QString name;
    ExprPtr target;
    ExprPtr index;
    std::vector<ExprPtr> values;
    ExprPtr cond;
    Block body, other;
    QStringList params;
};

// A whole script.
struct Program {
    Block statements;
};

// One mistake in a script.
struct Error {
    int line = 0;
    QString message;
    bool exportOnly = false;    // valid script that the static C export refuses, such as `on`
};

// Reads a script. On failure, returns false and fills `error`.
bool parse(const QString &source, Program *program, Error *error);

// The same, but reports every statement that fails, and fills `program` with the ones that
// parsed. Returns true if there were no errors.
bool parse(const QString &source, Program *program, QList<Error> *errors);

}  // namespace Ts
