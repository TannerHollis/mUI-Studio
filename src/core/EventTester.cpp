// SPDX-License-Identifier: GPL-3.0-only
#include "core/EventTester.h"

#include "core/TargetProfile.h"

#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <array>
#include <cstring>
#include <functional>
#include <utility>

#include "core/Project.h"
#include "core/ScriptProgram.h"
#include "core/XmlIO.h"

namespace {

constexpr int kBoards = 64;         // board functions that a test can stand in for

// The parameters in "void report(int value, const char name[])". `ok` turns false for one that can't be typed in.
QList<EventTester::Param> parameters(const QString &type, bool *ok)
{
    QList<EventTester::Param> out;
    const int from = int(type.indexOf(QLatin1Char('('))), to = int(type.lastIndexOf(QLatin1Char(')')));
    const QString inside = type.mid(from + 1, to - from - 1).trimmed();
    if (inside.isEmpty() || inside == QLatin1String("void")) return out;
    for (QString one : inside.split(QLatin1Char(','))) {
        EventTester::Param p;
        one = one.trimmed();
        p.array = one.endsWith(QLatin1String("[]"));
        if (p.array) one.chop(2);
        QStringList words = one.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        words.removeAll(QStringLiteral("const"));
        if (words.size() != 2 || words[1].startsWith(QLatin1Char('*'))) *ok = false;
        else if (words[0] == QLatin1String("int")) p.letter = 'i';
        else if (words[0] == QLatin1String("float")) p.letter = 'f';
        else if (words[0] == QLatin1String("char")) p.letter = 'c';
        else if (words[0] == QLatin1String("bool")) p.letter = 'b';
        else *ok = false;
        p.name = words.isEmpty() ? QString() : words.last();
        out << p;
    }
    return out;
}

QByteArray signatureOf(char result, const QList<EventTester::Param> &params)
{
    QByteArray s(1, result);
    for (const EventTester::Param &p : params) {
        s += p.letter;
        if (p.array) s += '[';
    }
    return s;
}

bool parse(char letter, const QString &text, int32_t *out)
{
    const QString t = text.trimmed();
    bool ok = false;
    if (letter == 'f') {
        const float f = t.toFloat(&ok);
        std::memcpy(out, &f, sizeof f);
    } else if (letter == 'b') {
        ok = t == QLatin1String("true") || t == QLatin1String("false") || t == QLatin1String("1") || t == QLatin1String("0");
        *out = t == QLatin1String("true") || t == QLatin1String("1");
    } else if (letter == 'c' && text.size() == 1 && !text[0].isDigit()) {
        ok = text[0].unicode() < 128;
        *out = text[0].unicode();
    } else {
        *out = t.toInt(&ok, 0);
    }
    return ok;
}

QString shown(char letter, mui_sc_value_t v)
{
    if (letter == 'f') return QString::number(double(v.f), 'g', 6);
    if (letter == 'b') return v.i ? QStringLiteral("true") : QStringLiteral("false");
    if (letter == 'c') return QStringLiteral("'%1'").arg(QChar(ushort(v.i & 0xFF)));
    return QString::number(v.i);
}

// The attribute that holds a member of an element, or nothing if this tag lacks the member.
QString attributeOf(const Node *n, const QString &member)
{
    const QString &tag = n->tag;
    if (member == QLatin1String("enabled")) return QStringLiteral("disabled");
    if (member == QLatin1String("checked"))
        return tag == QLatin1String("checkbox") || tag == QLatin1String("toggle") ? member : QString();
    if (member == QLatin1String("value"))
        return tag == QLatin1String("slider") || tag == QLatin1String("progress") ? member : QString();
    if (member == QLatin1String("selected")) return tag == QLatin1String("tabview") ? member : QString();
    if (member == QLatin1String("text"))
        return tag == QLatin1String("label") || tag == QLatin1String("button") || tag == QLatin1String("textfield") || tag == QLatin1String("textarea") ? member : QString();
    if (member == QLatin1String("choice")) return tag == QLatin1String("dialog") ? member : QString();
    return member;
}

void setAttribute(Node *n, const QString &name, const QString &value)
{
    for (Attr &a : n->attrs)
        if (a.name == name) {
            a.value = value;
            a.bare = false;
            return;
        }
    n->attrs.append({ name, value, false });
}

bool readFile(const Project &project, const QString &relative, QByteArray *out, QString *error)
{
    out->clear();
    if (relative.isEmpty()) return true;
    QFile f(project.resolve(relative));
    if (!f.open(QIODevice::ReadOnly)) {
        *error = QObject::tr("Can't read %1.").arg(relative);
        return false;
    }
    *out = f.readAll();
    return true;
}

}  // namespace

bool EventTester::load(const Project &project, const QString &screen, QString *error)
{
    ScriptProgram program;
    QByteArray global, board;
    if (!readFile(project, project.globalScript, &global, error) || !readFile(project, project.boardFile, &board, error)) return false;
    program.setGlobal(global);
    program.setBoard(board);
    program.setAssets(project.dataNames());
    program.setNoFloat(project.noFloat);
    program.setWithout(Targets::scriptWithout(project.target, project.noFloat));
    m_assets.clear();
    for (const Resource &r : project.resources) {
        if (r.kind != Resource::Kind::Data) continue;
        QFile f(project.resolve(r.source));
        if (f.open(QIODevice::ReadOnly)) m_assets.append({ r.name.toUtf8(), f.readAll() });
    }

    m_templates.clear();
    m_copies = 0;
    for (const QString &key : project.templates) {
        XmlResult parsed = XmlIO::parse(project.screenXml(key));
        if (!parsed.ok()) continue;
        const QString name = Project::templateName(key);
        if (!program.addTemplate(name, typedScriptsOf(parsed.root.get()), project.screenXml(key).toUtf8(), error)) return false;
        const QString old = tinyScriptProblem(parsed.root.get(), name);
        if (!old.isEmpty()) { *error = old; return false; }
        m_templates.emplace(name, std::move(parsed.root));
    }

    int number = 0;
    for (const QString &rel : project.screens) {
        const QString &name = rel;
        auto doc = std::make_unique<Document>();
        XmlResult parsed = XmlIO::parse(project.screenXml(rel));
        if (!parsed.ok()) {
            if (error) *error = QObject::tr("%1, line %2: %3").arg(rel).arg(parsed.errorLine).arg(parsed.error);
            return false;
        }
        doc->reset(parsed.root.release(), parsed.device);
        const QString old = tinyScriptProblem(doc->root(), name);
        if (!old.isEmpty()) { *error = old; return false; }
        const int n = program.addScreen(name, typedScriptsOf(doc->root()), XmlIO::write(doc->root(), doc->device()).toUtf8(), error);
        if (n < 0) return false;
        if (name == screen) {
            number = n;
            m_doc = std::move(doc);
        }
    }
    if (!m_doc) {
        *error = QObject::tr("The project has no screen named %1.").arg(screen);
        return false;
    }

    const mui_sc_input_t in = program.input();
    mui_sc_result_t result{};
    mui_sc_compile(&in, &result);
    if (result.error_count || !result.image) {
        QStringList problems;
        for (size_t i = 0; i < result.diag_count; ++i)
            if (!result.diags[i].warning) problems << program.describe(result.diags[i]);
        *error = problems.isEmpty() ? QObject::tr("The project has no scripts.") : problems.join(QLatin1Char('\n'));
        mui_sc_result_free(&result);
        return false;
    }
    m_image = QByteArray(reinterpret_cast<const char *>(result.image), qsizetype(result.size));
    mui_sc_result_free(&result);

    mui_sc_symbols_t symbols{};
    mui_sc_symbols(&in, &symbols);
    bool ok = true;
    for (size_t i = 0; i < symbols.count; ++i) {
        const mui_sc_symbol_t &y = symbols.list[i];
        const QString type = QString::fromUtf8(y.type), name = QString::fromUtf8(y.name);
        if (y.kind == MUI_SC_SYM_EVENT) {
            Event e{ name, {}, true };
            e.params = parameters(type, &e.testable);
            m_events << e;
        } else if (y.kind == MUI_SC_SYM_BOARD) {
            const QString head = type.section(QLatin1Char(' '), 0, 0);
            const char result0 = head == QLatin1String("void") ? 'v' : head == QLatin1String("float") ? 'f'
                                 : head == QLatin1String("char") ? 'c' : head == QLatin1String("bool") ? 'b' : 'i';
            const QList<Param> params = parameters(type, &ok);
            m_boards.append({ name, name.toUtf8(), signatureOf(result0, params) });
        }
    }
    mui_sc_symbols_free(&symbols);
    if (!ok || m_boards.size() > kBoards) {
        *error = QObject::tr("A test can't stand in for board functions that take structs, or for more than %1 board functions.").arg(kBoards);
        return false;
    }

    static const auto thunks = boardCalls(std::make_integer_sequence<int, kBoards>());
    for (int i = 0; i < m_boards.size(); ++i)
        m_table.append({ m_boards[i].utfName.constData(), m_boards[i].signature.constData(), thunks[size_t(i)] });
    for (const mui_sc_board_t &b : std::as_const(m_table)) m_tablePointers.append(&b);

    mui_sc_hooks_t hooks{};
    hooks.user = this;
    hooks.load = loadValue;
    hooks.save = saveValue;
    hooks.print = print;
    hooks.get = get;
    hooks.set = set;
    hooks.sys = sys;
    hooks.asset_find = assetFind;
    hooks.asset_size = assetSize;
    hooks.asset_read = assetRead;
    m_memory.resize(256 * 1024);
    mui_sc_status_t status = mui_sc_init(&m_vm, reinterpret_cast<const uint8_t *>(m_image.constData()), size_t(m_image.size()), m_memory.data(),
                                         size_t(m_memory.size()), m_tablePointers.constData(), size_t(m_tablePointers.size()), &hooks);
    if (status == MUI_SC_OK) status = mui_sc_enter(&m_vm, unsigned(number));
    if (status != MUI_SC_OK) {
        *error = QString::fromUtf8(mui_sc_status_text(status));
        return false;
    }
    runBindings();
    return true;
}

template <int... N> std::array<EventTester::BoardFn, sizeof...(N)> EventTester::boardCalls(std::integer_sequence<int, N...>)
{
    return { &EventTester::boardCall<N>... };
}

bool EventTester::fire(const QString &name, const QStringList &values, QString *error)
{
    const Event *event = nullptr;
    for (const Event &e : std::as_const(m_events))
        if (e.name == name) event = &e;
    if (!event || !event->testable || values.size() != event->params.size()) {
        *error = QObject::tr("That event can't be raised here.");
        return false;
    }
    QList<mui_sc_value_t> args;
    QList<QByteArray> blocks;
    QList<mui_sc_data_t> data;
    QList<size_t> counts;
    for (int i = 0; i < values.size(); ++i) {
        const Param &p = event->params[i];
        const QString bad = QObject::tr("“%1” is not a value for %2.").arg(values[i], p.name);
        int32_t v = 0;
        if (!p.array) {
            if (!parse(p.letter, values[i], &v)) { *error = bad; return false; }
            mui_sc_value_t a;
            a.i = v;
            args << a;
            continue;
        }
        QByteArray block;
        size_t count = 0;
        if (p.letter == 'c') {
            block = values[i].toUtf8();
            count = size_t(block.size()) + 1;       // with the final zero
            block.append('\0');
        } else {
            for (const QString &one : values[i].split(QLatin1Char(','), Qt::SkipEmptyParts)) {
                if (!parse(p.letter, one, &v)) { *error = bad; return false; }
                if (p.letter == 'b') block.append(char(v));
                else block.append(reinterpret_cast<const char *>(&v), sizeof v);
                ++count;
            }
        }
        blocks << block;
        counts << count;
    }
    for (int i = 0; i < blocks.size(); ++i) data.append({ blocks[i].constData(), counts[i] });

    const QByteArray signature = signatureOf('v', event->params), utfName = name.toUtf8();
    const mui_sc_status_t status = mui_sc_event(&m_vm, utfName.constData(), signature.constData(), args.constData(), data.constData(), nullptr);
    if (status == MUI_SC_E_NAME) {
        m_log << QObject::tr("%1: no script on this screen handles it.").arg(name);
        return true;
    }
    if (status != MUI_SC_OK) {
        *error = m_vm.fault_line ? QObject::tr("The script stopped on line %1: %2.").arg(m_vm.fault_line).arg(QString::fromUtf8(mui_sc_status_text(status)))
                                 : QString::fromUtf8(mui_sc_status_text(status));
        return false;
    }
    runBindings();
    return true;
}

void EventTester::runBindings()
{
    const mui_sc_status_t status = mui_sc_bindings(&m_vm);
    if (status != MUI_SC_OK) m_log << QStringLiteral("bind: %1").arg(QString::fromUtf8(mui_sc_status_text(status)));
}

namespace {

// The number of the copy of a template that an element is in, or 0.
int copyOf(const Node *n)
{
    for (; n; n = n->parent) {
        const QString id = n->attr(QStringLiteral("id"));
        if (id.startsWith(QLatin1Char('#'))) return id.mid(1).section(QLatin1Char('.'), 0, 0).toInt();
    }
    return 0;
}

}  // namespace

QList<EventTester::Click> EventTester::clickable() const
{
    QList<Click> out;
    std::function<void(const Node *)> walk = [&](const Node *n) {
        if (!n->isElement()) return;
        if (!n->attr(QStringLiteral("onclick")).isEmpty()) {
            QString label = n->attr(QStringLiteral("id"));
            if (label.isEmpty()) {
                label = QStringLiteral("%1 “%2”").arg(n->tag, n->has(QStringLiteral("text")) ? n->attr(QStringLiteral("text")) : n->text.trimmed());
                if (const int copy = copyOf(n)) label += QStringLiteral(" in #%1").arg(copy);
            }
            out.append({ n->uid, label });
        }
        for (const Node *c : n->children) walk(c);
    };
    walk(m_doc->root());
    return out;
}

bool EventTester::click(quint64 uid, QString *error)
{
    // The elements of a copy are not in the index of the document, so this walks the tree.
    QList<Node *> todo{ m_doc->root() };
    Node *n = nullptr;
    while (!n && !todo.isEmpty()) {
        Node *next = todo.takeFirst();
        if (next->uid == uid) n = next;
        todo << next->children;
    }
    const QByteArray name = n ? n->attr(QStringLiteral("onclick")).toUtf8() : QByteArray();
    if (name.isEmpty()) {
        *error = QObject::tr("That element has no On click script.");
        return false;
    }
    const char *signature = mui_sc_signature(&m_vm, name.constData());
    const QByteArray id = n->has(QStringLiteral("id")) ? n->attr(QStringLiteral("id")).toUtf8() : QByteArray("~self");
    m_target = n;
    m_vm.fault_line = 0;
    mui_sc_status_t status = MUI_SC_E_NAME;
    mui_sc_value_t self;
    if (signature && !std::strcmp(signature, "v")) status = mui_sc_call(&m_vm, name.constData(), "v", nullptr, nullptr);
    else if (signature && !std::strcmp(signature, "ve") && mui_sc_element(&m_vm, id.constData(), &self))
        status = mui_sc_call(&m_vm, name.constData(), "ve", &self, nullptr);
    m_target = nullptr;
    if (status == MUI_SC_E_NAME) {
        m_log << QObject::tr("%1: no script on this screen handles it.").arg(QString::fromUtf8(name));
        return true;
    }
    if (status != MUI_SC_OK) {
        *error = m_vm.fault_line ? QObject::tr("The script stopped on line %1: %2.").arg(m_vm.fault_line).arg(QString::fromUtf8(mui_sc_status_text(status)))
                                 : QString::fromUtf8(mui_sc_status_text(status));
        return false;
    }
    runBindings();
    return true;
}

Node *EventTester::element(const QString &id) const
{
    if (id == QLatin1String("~self")) return m_target;
    QList<Node *> todo{ m_doc->root() };
    while (!todo.isEmpty()) {
        Node *n = todo.takeFirst();
        if (n->isElement() && n->attr(QStringLiteral("id")) == id) return n;
        todo << n->children;
    }
    return nullptr;
}

int EventTester::addCopy(Node *parent, const QString &name)
{
    const auto it = m_templates.find(name);
    if (it == m_templates.end() || m_copies >= 4095) return 0;
    const Node *element = nullptr;
    for (const Node *c : it->second->children)
        if (c->isElement() && c->tag != QLatin1String("script") && c->tag != QLatin1String("style")) element = c;
    if (!element) return 0;
    const int number = ++m_copies;
    const QString prefix = QStringLiteral("#%1").arg(number);
    std::function<Node *(const Node *, Node *)> copy = [&](const Node *from, Node *to) {
        auto *n = new Node(from->tag);
        n->attrs = from->attrs;
        n->text = from->text;
        n->cdata = from->cdata;
        n->parent = to;
        if (n->has(QStringLiteral("id"))) setAttribute(n, QStringLiteral("id"), prefix + QLatin1Char('.') + n->attr(QStringLiteral("id")));
        for (const Node *c : from->children) n->children.append(copy(c, n));
        return n;
    };
    Node *root = copy(element, parent);
    setAttribute(root, QStringLiteral("id"), prefix);
    parent->children.append(root);
    return number;
}

bool EventTester::get(const char *id, const char *property, int32_t *number, const char **text, void *user)
{
    auto *t = static_cast<EventTester *>(user);
    const Node *n = t->element(QString::fromUtf8(id));
    const QString member = QString::fromLatin1(property);
    const QString attr = n ? attributeOf(n, member) : QString();
    if (attr.isEmpty()) return false;
    if (member == QLatin1String("text")) {
        t->m_text = (n->has(attr) ? n->attr(attr) : n->text).toUtf8();
        *text = t->m_text.constData();
        return true;
    }
    const bool flag = member == QLatin1String("hidden") || member == QLatin1String("enabled") || member == QLatin1String("checked");
    if (flag) {
        const bool on = n->has(attr) && n->attr(attr) != QLatin1String("false") && n->attr(attr) != QLatin1String("0");
        *number = member == QLatin1String("enabled") ? !on : on;
        return true;
    }
    if (member == QLatin1String("choice")) { *number = -1; return true; }     // a test answers no dialog
    bool ok = false;
    *number = n->attr(attr).toInt(&ok);
    if (ok) return true;
    const QRect r = t->m_rects.value(n->uid);
    if (member == QLatin1String("x")) *number = r.x();
    else if (member == QLatin1String("y")) *number = r.y();
    else if (member == QLatin1String("w")) *number = r.width();
    else if (member == QLatin1String("h")) *number = r.height();
    else *number = member == QLatin1String("opacity") ? 255 : 0;
    return true;
}

bool EventTester::set(const char *id, const char *property, int32_t number, const char *text, void *user)
{
    Node *n = static_cast<EventTester *>(user)->element(QString::fromUtf8(id));
    const QString member = QString::fromLatin1(property);
    const QString attr = n ? attributeOf(n, member) : QString();
    if (attr.isEmpty() || member == QLatin1String("choice")) return false;
    if (member == QLatin1String("text")) {
        setAttribute(n, attr, QString::fromUtf8(text ? text : ""));
        n->text.clear();
    } else if (member == QLatin1String("enabled")) {
        setAttribute(n, attr, number ? QStringLiteral("false") : QStringLiteral("true"));
    } else if (member == QLatin1String("hidden") || member == QLatin1String("checked")) {
        setAttribute(n, attr, number ? QStringLiteral("true") : QStringLiteral("false"));
    } else {
        setAttribute(n, attr, QString::number(number));
    }
    return true;
}

bool EventTester::sys(unsigned what, const int32_t *numbers, const char *const *texts, int32_t *result, void *user)
{
    auto *t = static_cast<EventTester *>(user);
    auto said = [t](const QString &line) { t->m_log << line; };
    switch (what) {
    case MUI_SC_SYS_AFTER:
    case MUI_SC_SYS_EVERY:
        said(QObject::tr("timer: %1() after %2 ms (a test doesn't run timers)").arg(QString::fromUtf8(texts[0])).arg(numbers[0]));
        *result = 1;
        return true;
    case MUI_SC_SYS_CANCEL:
        said(QObject::tr("cancel timer %1").arg(numbers[0]));
        *result = 1;
        return true;
    case MUI_SC_SYS_NAVIGATE:
        said(QObject::tr("asked to show the screen %1").arg(QString::fromUtf8(texts[0])));
        *result = 1;
        return true;
    case MUI_SC_SYS_COPY:                                   // the copy of the element that was clicked
        *result = copyOf(t->m_target);
        return true;
    case MUI_SC_SYS_MILLIS:                                 // no time passes in a test
        *result = 0;
        return true;
    case MUI_SC_SYS_BACK:
        said(QObject::tr("asked to go back"));
        *result = 1;
        return true;
    case MUI_SC_SYS_FIND:
        *result = t->element(QString::fromUtf8(texts[0])) != nullptr;
        return true;
    case MUI_SC_SYS_ADD: {
        Node *parent = texts[0][0] ? t->element(QString::fromUtf8(texts[0])) : t->m_doc->root();
        *result = parent ? t->addCopy(parent, QString::fromUtf8(texts[1])) : 0;    // 0 if it isn't added, as on the device
        return true;
    }
    default:
        break;
    }
    Node *n = t->element(QString::fromUtf8(texts[0]));
    if (!n) return false;
    switch (what) {
    case MUI_SC_SYS_GET: {
        int32_t number = 0;
        const char *text = nullptr;
        *result = get(texts[0], texts[1], &number, &text, user) && !text ? number : 0;
        return true;
    }
    case MUI_SC_SYS_SET:
        *result = set(texts[0], texts[1], numbers[0], nullptr, user);
        return true;
    case MUI_SC_SYS_ON:
    case MUI_SC_SYS_OFF:                                    // a test raises board events, which no element handles
        *result = 1;
        return true;
    case MUI_SC_SYS_ITEMS:
        said(QObject::tr("rows of %1: %2").arg(QString::fromUtf8(texts[0]), QString::fromUtf8(texts[1])));
        *result = 1;
        return true;
    case MUI_SC_SYS_POINT_SET:
        said(QObject::tr("chart %1: series %2, value %3").arg(QString::fromUtf8(texts[0])).arg(numbers[0]).arg(numbers[2]));
        *result = 1;
        return true;
    case MUI_SC_SYS_POINT:                                  // a test keeps no chart samples
        *result = 0;
        return true;
    case MUI_SC_SYS_FOCUS:
        said(QObject::tr("focus %1").arg(QString::fromUtf8(texts[0])));
        *result = 1;
        return true;
    case MUI_SC_SYS_REMOVE:
        if (!n->parent) return false;
        for (const Node *p = t->m_target; p; p = p->parent)
            if (p == n) t->m_target = nullptr;          // the clicked element goes with it
        n->parent->children.removeOne(n);
        delete n;
        *result = 1;
        return true;
    case MUI_SC_SYS_CLEAR:
        for (const Node *p = t->m_target ? t->m_target->parent : nullptr; p; p = p->parent)
            if (p == n) t->m_target = nullptr;
        qDeleteAll(n->children);
        n->children.clear();
        *result = 1;
        return true;
    case MUI_SC_SYS_ANIMATE:                                // a test shows where the animation ends
        *result = set(texts[0], texts[1], numbers[0], nullptr, user);
        return true;
    case MUI_SC_SYS_IS: {
        static const char *const names[] = { "x", "y", "w", "h", "hidden", "enabled", "opacity", "checked", "value", "selected", "choice", "text" };
        if (uint32_t(numbers[0]) >= sizeof names / sizeof names[0]) return false;
        *result = !attributeOf(n, QLatin1String(names[numbers[0]])).isEmpty();
        return true;
    }
    default:
        return false;
    }
}

void EventTester::print(const char *text, void *user)
{
    static_cast<EventTester *>(user)->m_log << QStringLiteral("print: %1").arg(QString::fromUtf8(text));
}

// `persist` variables last as long as the test does.
// A handle is the place in the list, from 1.
int32_t EventTester::assetFind(const char *name, void *user)
{
    const auto &assets = static_cast<EventTester *>(user)->m_assets;
    for (int i = 0; i < assets.size(); ++i)
        if (assets[i].first == name) return i + 1;
    return 0;
}

int32_t EventTester::assetSize(int32_t handle, void *user)
{
    const auto &assets = static_cast<EventTester *>(user)->m_assets;
    return handle > 0 && handle <= assets.size() ? int32_t(assets[handle - 1].second.size()) : -1;
}

bool EventTester::assetRead(int32_t handle, uint32_t offset, void *data, uint32_t len, void *user)
{
    const auto &assets = static_cast<EventTester *>(user)->m_assets;
    if (handle <= 0 || handle > assets.size()) return false;
    const QByteArray &bytes = assets[handle - 1].second;
    if (quint64(offset) + len > quint64(bytes.size())) return false;
    std::memcpy(data, bytes.constData() + offset, len);
    return true;
}

bool EventTester::loadValue(uint32_t key, void *data, uint32_t size, void *user)
{
    const QByteArray v = static_cast<EventTester *>(user)->m_stored.value(key);
    if (uint32_t(v.size()) != size) return false;
    std::memcpy(data, v.constData(), size);
    return true;
}

void EventTester::saveValue(uint32_t key, const void *data, uint32_t size, void *user)
{
    static_cast<EventTester *>(user)->m_stored.insert(key, QByteArray(static_cast<const char *>(data), qsizetype(size)));
}

template <int N> mui_sc_value_t EventTester::boardCall(mui_sc_vm_t *vm, const mui_sc_value_t *args, void *user)
{
    static_cast<EventTester *>(user)->called(N, vm, args);
    mui_sc_value_t zero;
    zero.i = 0;                 // a test has no board to ask, so every result is 0
    return zero;
}

void EventTester::called(int board, mui_sc_vm_t *vm, const mui_sc_value_t *args)
{
    const Board &b = m_boards[board];
    QStringList out;
    int at = 0;
    for (int i = 1; i < b.signature.size(); ++i) {
        const char letter = b.signature[i];
        if (i + 1 < b.signature.size() && b.signature[i + 1] == '[') {
            const size_t width = letter == 'c' || letter == 'b' ? 1 : 4;
            size_t count = 0;
            const char *p = static_cast<const char *>(mui_sc_array(vm, args + at, width, &count));
            if (p && letter == 'c') {
                out << QStringLiteral("\"%1\"").arg(QString::fromUtf8(p, qsizetype(qstrnlen(p, count))));
            } else {
                QStringList items;
                for (size_t k = 0; p && k < count && k < 16; ++k) {
                    mui_sc_value_t v;
                    v.i = 0;
                    std::memcpy(&v.i, p + k * width, width);
                    items << shown(letter, v);
                }
                out << QStringLiteral("{%1}").arg(items.join(QStringLiteral(", ")));
            }
            at += 2;
            ++i;
        } else {
            out << shown(letter, args[at++]);
        }
    }
    m_log << QStringLiteral("board_%1(%2)").arg(b.name, out.join(QStringLiteral(", ")));
}
