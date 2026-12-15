#include "core/ScriptCheck.h"

#include <QRegularExpression>

#include "core/TsToC.h"

#include <QDir>
#include <QFile>
#include <functional>
#include <QCryptographicHash>
#include <QDateTime>
#include <QFileInfo>
#include <QSet>

#include "core/Project.h"
#include "core/XmlIO.h"

namespace ScriptCheck {

QList<Problem> check(const QString &script, const QStringList &ids, const QHash<QString, QString> &otherScreens)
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

    // A script finds the elements of its own screen. An id from another screen gives nothing at run time.
    static const QRegularExpression findCall(QStringLiteral("\\bfind\\s*\\(\\s*([\"'])([^\"']*)\\1"));
    const QStringList lines = script.split(QLatin1Char('\n'));
    for (int i = 0; i < lines.size(); ++i) {
        QString code;
        QChar quote;
        for (QChar c : lines[i]) {                     // cut the comment
            if (quote.isNull() && c == QLatin1Char('#')) break;
            if (quote.isNull() && (c == QLatin1Char('"') || c == QLatin1Char('\''))) quote = c;
            else if (c == quote) quote = QChar();
            code += c;
        }
        auto it = findCall.globalMatch(code);
        while (it.hasNext()) {
            const QString id = it.next().captured(2);
            if (id.isEmpty() || ids.contains(id)) continue;
            Problem p;
            p.line = i + 1;
            if (otherScreens.contains(id)) {
                p.message = QObject::tr("The id “%1” is on the screen “%2”. A script finds only the elements of its own screen, so find gives nothing here.").arg(id, otherScreens.value(id));
            } else {
                p.message = QObject::tr("No element in the project has the id “%1”. A script can find an element that it added while it runs, but the exported C code can't add elements.").arg(id);
                p.exportOnly = true;
            }
            out.append(p);
        }
    }
    return out;
}

}  // namespace ScriptCheck

namespace ScriptCheck {

QHash<QString, QString> idsOfOtherScreens(const Project &project, const QString &currentPath)
{
    struct Entry {
        qint64 mtime = 0, size = -1;
        QStringList ids;
    };
    static QHash<QString, Entry> cache;
    QHash<QString, QString> out;
    const QString current = QDir::cleanPath(currentPath);
    for (const QString &rel : project.screens) {
        const QString path = project.resolve(rel);
        if (QDir::cleanPath(path) == current) continue;
        const QFileInfo fi(path);
        Entry &e = cache[path];
        if (e.mtime != fi.lastModified().toMSecsSinceEpoch() || e.size != fi.size()) {
            e = Entry();
            e.mtime = fi.lastModified().toMSecsSinceEpoch();
            e.size = fi.size();
            QFile f(path);
            if (f.open(QIODevice::ReadOnly)) {
                const XmlResult r = XmlIO::parse(QString::fromUtf8(f.readAll()));
                std::function<void(const Node *)> walk = [&](const Node *n) {
                    if (n->isElement() && n->has(QStringLiteral("id"))) e.ids << n->attr(QStringLiteral("id"));
                    for (const Node *c : n->children) walk(c);
                };
                if (r.ok()) walk(r.root.get());
            }
        }
        const QString name = fi.completeBaseName();
        for (const QString &id : e.ids)
            if (!out.contains(id)) out.insert(id, name);
    }
    return out;
}

}  // namespace ScriptCheck
