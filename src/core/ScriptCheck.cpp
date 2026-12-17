#include <array>
#include <vector>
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
#include "mui_sc.h"
#include "mui_sc_xml.h"

namespace ScriptCheck {

QHash<QString, QHash<QString, QString>> templateParts(const Project &project)
{
    QHash<QString, QHash<QString, QString>> out;
    for (const QString &key : project.templates) {
        QHash<QString, QString> &parts = out[Project::templateName(key)];
        const XmlResult xml = XmlIO::parse(project.screenXml(key));
        if (!xml.ok()) continue;
        std::function<void(const Node *)> walk = [&](const Node *n) {
            const QString id = n->attr(QStringLiteral("id"));
            if (!id.isEmpty()) parts.insert(id, n->tag);
            for (const Node *c : n->children) walk(c);
        };
        walk(xml.root.get());
    }
    return out;
}

QList<Problem> check(const QString &script, const QStringList &ids, const QHash<QString, QString> &otherScreens,
                     const QStringList &templates)
{
    QList<Problem> out;
    if (script.trimmed().isEmpty()) return out;

    TsToC::ScriptSource src;
    src.screen = QStringLiteral("s");
    src.text = script;
    QList<TsToC::ElementId> elements;
    for (const QString &id : ids) elements.append({ id, TsToC::cIdent(id) });
    const TsToC::Result r = TsToC::generate({ src }, { src.screen }, { { src.screen, elements } }, templates);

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
                p.message = QObject::tr("No element in the project has the id “%1”. A copy of a template has no id of its own; keep what add() returns instead.").arg(id);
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
        QString text;
        QStringList ids;
    };
    static QHash<QString, Entry> cache;
    QHash<QString, QString> out;
    for (const QString &name : project.screens) {
        if (name == currentPath) continue;
        const QString text = project.screenText.value(name);
        Entry &e = cache[name];
        if (e.text != text) {
            e = Entry();
            e.text = text;
            std::function<void(const Node *)> walk = [&](const Node *n) {
                if (n->isElement() && n->has(QStringLiteral("id"))) e.ids << n->attr(QStringLiteral("id"));
                for (const Node *c : n->children) walk(c);
            };
            const XmlResult r = XmlIO::parse(text);
            if (r.ok()) walk(r.root.get());
        }
        for (const QString &id : e.ids)
            if (!out.contains(id)) out.insert(id, name);
    }
    return out;
}

}  // namespace ScriptCheck

namespace ScriptCheck {

namespace {
// Gives `use` the compiler's input for these blocks.
template <class Use>
void withInput(const QList<TypedBlock> &blocks, const QString &board, const QHash<int, QByteArray> &screenXml,
               const TemplateText &templates, const Use &use)
{
    QList<QByteArray> utf8;
    for (const TypedBlock &b : blocks) utf8 << b.text.toUtf8();
    const QByteArray boardUtf8 = board.toUtf8();

    QList<mui_sc_source_t> units;
    for (int i = 0; i < blocks.size(); ++i)
        units.append({ "script", utf8[i].constData(), size_t(utf8[i].size()), blocks[i].firstLine, blocks[i].screen, nullptr,
                       blocks[i].templateName.isEmpty() ? nullptr : blocks[i].templateName.constData() });
    const mui_sc_source_t boardUnit{ "board", boardUtf8.constData(), size_t(boardUtf8.size()), 1, 0, nullptr, nullptr };

    // A template whose markup is wrong has no parts here. Its own check reports it.
    std::vector<std::array<char, 32>> tags(size_t(templates.size()));
    std::vector<mui_sc_elements_t> parts(size_t(templates.size()), mui_sc_elements_t{});
    QList<mui_sc_template_t> list;
    for (int i = 0; i < templates.size(); ++i) {
        const QByteArray &text = templates[i].second;
        mui_sc_template_from_xml(text.constData(), size_t(text.size()), tags[size_t(i)].data(), &parts[size_t(i)]);
        list.append({ templates[i].first.constData(), tags[size_t(i)].data(), parts[size_t(i)].list, parts[size_t(i)].count });
    }

    mui_sc_input_t in{};
    in.units = units.constData();
    in.unit_count = size_t(units.size());
    in.board = board.isEmpty() ? nullptr : &boardUnit;
    // A screen whose XML is wrong adds the elements that came before the mistake. Its own check reports it.
    mui_sc_elements_t elements{};
    for (auto it = screenXml.cbegin(); it != screenXml.cend(); ++it)
        mui_sc_elements_from_xml(it.value().constData(), size_t(it.value().size()), it.key(), &elements);
    in.elements = elements.list;
    in.element_count = elements.count;
    in.templates = list.constData();
    in.template_count = size_t(list.size());
    use(in, utf8, boardUtf8);
    mui_sc_elements_free(&elements);
    for (mui_sc_elements_t &p : parts) mui_sc_elements_free(&p);
}
}  // namespace

QList<ScriptIntel::Scope::Name> typedNames(const QList<TypedBlock> &blocks, const QString &board, const QHash<int, QByteArray> &screenXml,
                                           const TemplateText &templates)
{
    QList<ScriptIntel::Scope::Name> out;
    withInput(blocks, board, screenXml, templates, [&](const mui_sc_input_t &in, const QList<QByteArray> &, const QByteArray &) {
        mui_sc_symbols_t symbols{};
        mui_sc_symbols(&in, &symbols);
        for (size_t i = 0; i < symbols.count; ++i) {
            const mui_sc_symbol_t &s = symbols.list[i];
            if (s.kind == MUI_SC_SYM_EVENT) continue;       // the firmware raises those
            out.append({ QString::fromUtf8(s.name), QString::fromUtf8(s.type), QString::fromUtf8(s.function),
                         s.kind == MUI_SC_SYM_FUNCTION || s.kind == MUI_SC_SYM_BOARD });
        }
        mui_sc_symbols_free(&symbols);
    });
    return out;
}

QList<Problem> checkTyped(const QList<TypedBlock> &blocks, const QString &board, const QHash<int, QByteArray> &screenXml,
                          const QList<QByteArray> *assets, const TemplateText &templates)
{
    QList<Problem> out;
    withInput(blocks, board, screenXml, templates, [&](const mui_sc_input_t &input, const QList<QByteArray> &utf8, const QByteArray &boardUtf8) {
    mui_sc_input_t in = input;
    in.check_only = true;
    QList<const char *> names;
    static const char *const none[] = { nullptr };
    if (assets) {
        for (const QByteArray &a : *assets) names.append(a.constData());
        in.assets = names.isEmpty() ? none : names.constData();
        in.asset_count = size_t(names.size());
    }
    mui_sc_result_t result{};
    mui_sc_compile(&in, &result);

    for (size_t i = 0; i < result.diag_count; ++i) {
        const mui_sc_diag_t &d = result.diags[i];
        Problem p;
        p.block = d.unit == MUI_SC_UNIT_BOARD ? kBoard : d.unit;
        p.line = d.line;
        p.warning = d.warning;
        p.message = QString::fromUtf8(d.message);
        // The compiler counts bytes, and the editor counts characters.
        const bool inBoard = p.block == kBoard;
        const QByteArray &source = inBoard ? boardUtf8 : utf8.value(p.block);
        const QList<QByteArray> lines = source.split('\n');
        const QByteArray line = lines.value(d.line - (inBoard ? 1 : blocks.value(p.block).firstLine));
        const int before = QString::fromUtf8(line.left(d.column - 1)).size();
        p.column = before + 1;
        p.length = QString::fromUtf8(line.mid(d.column - 1, d.length)).size();
        out.append(p);
    }
    mui_sc_result_free(&result);
    });
    return out;
}

}  // namespace ScriptCheck
