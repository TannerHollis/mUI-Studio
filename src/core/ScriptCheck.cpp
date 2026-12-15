#include "core/ScriptCheck.h"

#include <QRegularExpression>

#include "core/TsToC.h"

namespace ScriptCheck {

QList<Problem> check(const QString &script, const QStringList &ids)
{
    QList<Problem> out;
    if (script.trimmed().isEmpty()) return out;

    TsToC::ScriptSource src;
    src.screen = QStringLiteral("s");
    src.text = script;
    QList<TsToC::ElementId> elements;
    for (const QString &id : ids) elements.append({ id, TsToC::cIdent(id) });
    const TsToC::Result r = TsToC::generate({ src }, { src.screen }, { { src.screen, elements } });

    // "file:line: message", where the file is empty.
    static const QRegularExpression format(QStringLiteral("^[^:]*:(\\d+): (.*)$"), QRegularExpression::DotMatchesEverythingOption);
    for (const QString &e : r.errors) {
        const QRegularExpressionMatch m = format.match(e);
        Problem p;
        p.line = m.hasMatch() ? m.captured(1).toInt() : 1;
        p.message = m.hasMatch() ? m.captured(2) : e;
        p.exportOnly = p.message.contains(QStringLiteral("isn't supported in exported C code"));
        out.append(p);
    }
    return out;
}

}  // namespace ScriptCheck
