// SPDX-License-Identifier: GPL-3.0-only
#include "core/ScriptProgram.h"

#include <QObject>

#include "core/ScriptStarter.h"

namespace {
void collect(const Node *n, QList<QPair<QString, QByteArray>> *out)
{
    // A script of comments only, such as the one that Studio starts with, adds nothing to the build.
    if (n->tag == QLatin1String("script") && n->attr(QStringLiteral("type")) == QLatin1String("muis") && ScriptStarter::hasCode(n->text))
        out->append({ n->attr(QStringLiteral("name"), QStringLiteral("script %1").arg(out->size() + 1)), n->text.toUtf8() });
    for (const Node *c : n->children) collect(c, out);
}
}  // namespace

QList<QPair<QString, QByteArray>> typedScriptsOf(const Node *root)
{
    QList<QPair<QString, QByteArray>> out;
    collect(root, &out);
    return out;
}

QString tinyScriptProblem(const Node *root, const QString &where)
{
    QList<const Node *> todo{ root };
    while (!todo.isEmpty()) {
        const Node *n = todo.takeFirst();
        if (n->tag == QLatin1String("script") && n->attr(QStringLiteral("type")) != QLatin1String("muis") && !n->text.trimmed().isEmpty())
            return QObject::tr("%1: A script is TinyScript, which mUI no longer has. Rewrite it in muis, and give it type=\"muis\".").arg(where);
        for (const Node *c : n->children) todo << c;
    }
    return {};
}

void ScriptProgram::setGlobal(const QByteArray &text)
{
    if (!text.isEmpty()) m_units.prepend({ QObject::tr("global script").toUtf8(), text, {}, 0 });
}

int ScriptProgram::addScreen(const QString &name, const QList<QPair<QString, QByteArray>> &scripts, const QByteArray &xml, QString *error)
{
    if (scripts.isEmpty()) return 0;
    if (m_screens == 255) {
        *error = QObject::tr("More than 255 screens have scripts.");
        return -1;
    }
    const int number = ++m_screens;
    for (const auto &s : scripts)
        m_units.append({ QObject::tr("%1, script “%2”").arg(name, s.first).toUtf8(), s.second, name.toUtf8(), number });
    if (!mui_sc_elements_from_xml(xml.constData(), size_t(xml.size()), number, &m_elements)) {
        *error = QObject::tr("%1, line %2: %3").arg(name).arg(m_elements.line).arg(QString::fromUtf8(m_elements.error));
        return -1;
    }
    return number;
}

ScriptProgram::~ScriptProgram()
{
    mui_sc_elements_free(&m_elements);
    for (Template *t : std::as_const(m_templates)) mui_sc_elements_free(&t->parts);
    qDeleteAll(m_templates);
}

bool ScriptProgram::addTemplate(const QString &name, const QList<QPair<QString, QByteArray>> &scripts, const QByteArray &xml, QString *error)
{
    auto *t = new Template;
    t->name = name.toUtf8();
    m_templates.append(t);
    if (!mui_sc_template_from_xml(xml.constData(), size_t(xml.size()), t->tag, &t->parts)) {
        *error = QObject::tr("The template %1: %2").arg(name, QString::fromUtf8(t->parts.error));
        return false;
    }
    for (const auto &s : scripts)
        m_units.append({ QObject::tr("template %1, script “%2”").arg(name, s.first).toUtf8(), s.second, t->name, 0, true });
    return true;
}

mui_sc_input_t ScriptProgram::input()
{
    m_sources.clear();
    for (const Unit &u : m_units)
        m_sources.append({ u.name.constData(), u.text.constData(), size_t(u.text.size()), 1, u.screen,
                           u.screen ? u.screenName.constData() : nullptr, u.isTemplate ? u.screenName.constData() : nullptr });
    m_boardSource = { "board", m_board.constData(), size_t(m_board.size()), 1, 0, nullptr, nullptr };
    m_templateList.clear();
    for (const Template *t : std::as_const(m_templates))
        m_templateList.append({ t->name.constData(), t->tag, t->parts.list, t->parts.count });
    mui_sc_input_t in{};
    in.templates = m_templateList.constData();
    in.template_count = size_t(m_templateList.size());
    in.units = m_sources.constData();
    in.unit_count = size_t(m_sources.size());
    in.board = m_board.isEmpty() ? nullptr : &m_boardSource;
    in.elements = m_elements.list;
    in.element_count = m_elements.count;
    // NULL would accept every name, so an empty list points at something too.
    m_assetNames.clear();
    for (const QByteArray &a : std::as_const(m_assets)) m_assetNames.append(a.constData());
    static const char *const none[] = { nullptr };
    in.assets = m_assetNames.isEmpty() ? none : m_assetNames.constData();
    in.asset_count = size_t(m_assetNames.size());
    in.no_float = m_noFloat;
    in.without = m_without;
    return in;
}

QString ScriptProgram::describe(const mui_sc_diag_t &d) const
{
    const QString where = d.unit == MUI_SC_UNIT_BOARD ? QObject::tr("board declarations") : QString::fromUtf8(m_units.value(d.unit).name);
    return QObject::tr("%1, line %2: %3").arg(where).arg(d.line).arg(QString::fromUtf8(d.message));
}
