// SPDX-License-Identifier: GPL-3.0-only
// The rules of a `<style>` element, as the runtime reads them: `selector, selector { key: value; ... }`.
// A selector is a tag name or a `.class`. An attribute on the element beats a class rule, a class rule
// beats a tag rule, and a later rule beats an earlier one.
#pragma once

#include <QList>
#include <QPair>
#include <QMap>
#include <QString>
#include <QStringList>
#include <optional>

class Node;

// None of these functions keeps state, so any thread may call them.
namespace StyleRules {

// One rule of a style sheet.
struct Rule {
    QString selector;                           // "button" or ".danger"
    QList<QPair<QString, QString>> decls;       // in order
    int line = 1;                               // where its selector starts, for messages
};

// One thing wrong in a style sheet, with the line that it is on.
struct Problem {
    int line = 1;
    QString text;
};

// Reads the rules the way the runtime does, and skips what it skips.
QList<Rule> parse(const QString &text);

// What is wrong with a sheet: a rule with no braces, a selector that is neither a tag nor a class, a property
// that a rule can't set. The runtime skips these silently, and Studio doesn't.
// `tags` are the tags that a selector may name. `off` says why a property is not allowed on this board, by its name:
// the target of the project leaves it out.
QList<Problem> check(const QString &text, const QStringList &tags, const QMap<QString, QString> &off = {});

// The value that the runtime gives `key` on an element with this tag and class list, or nothing if no rule sets it.
// A rule can set an empty value, as in `radius:`, and that is a value too. An attribute on the element is not
// considered here.
std::optional<QString> valueFor(const QList<Rule> &rules, const QString &tag, const QString &classes, const QString &key);

// The properties that a rule can set, from the runtime's table.
QStringList properties();

// Writes what the rules give into the attributes of every element, takes out the `class` attributes and the `<style>`
// elements, and so makes a tree that needs no rules. A static export uses it, because the device has no rules.
void fold(Node *root);

}  // namespace StyleRules
