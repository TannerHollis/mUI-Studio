// SPDX-License-Identifier: GPL-3.0-only
#include "core/XmlIO.h"

#include <QFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextStream>

namespace {

// ------------------------------------------------------------------- reader

class Reader {
public:
    explicit Reader(const QString &s) : m_s(s) {}

    XmlResult run()
    {
        XmlResult result;
        if (m_s.startsWith(QChar(0xFEFF))) ++m_pos;                      // a byte order mark
        std::unique_ptr<Node> root;
        std::vector<Node *> stack;

        auto fail = [&](const QString &message) {
            result.errorLine = m_line;
            result.error = message;
            result.root.reset();
        };

        while (m_pos < m_s.size()) {
            if (peek("<!--")) {
                const int end = m_s.indexOf(QStringLiteral("-->"), m_pos + 4);
                if (end < 0) { fail(QObject::tr("A comment is never closed.")); return result; }
                const QString body = m_s.mid(m_pos + 4, end - m_pos - 4);
                advanceTo(end + 3);
                if (!stack.empty()) addChild(stack.back(), Node::comment(body.trimmed()));
                // A comment outside the root is dropped; the writer has no place for it.
            } else if (peek("<![CDATA[")) {
                const int end = m_s.indexOf(QStringLiteral("]]>"), m_pos + 9);
                if (end < 0) { fail(QObject::tr("A CDATA section is never closed.")); return result; }
                if (stack.empty()) { fail(QObject::tr("Text outside the root element.")); return result; }
                Node *top = stack.back();
                if (!top->cdata) { top->text.clear(); top->cdata = true; }
                top->text += m_s.mid(m_pos + 9, end - m_pos - 9);
                advanceTo(end + 3);
            } else if (peek("<?")) {
                const int end = m_s.indexOf(QStringLiteral("?>"), m_pos + 2);
                if (end < 0) { fail(QObject::tr("A processing instruction is never closed.")); return result; }
                const QString body = m_s.mid(m_pos + 2, end - m_pos - 2);
                advanceTo(end + 2);
                // "mgui-studio" is the name that files had before the rename.
                if (body.startsWith(QStringLiteral("mui-studio")) || body.startsWith(QStringLiteral("mgui-studio"))) readDevice(body, result.device);
            } else if (peek("<!")) {
                const int end = m_s.indexOf(QLatin1Char('>'), m_pos);
                if (end < 0) { fail(QObject::tr("A declaration is never closed.")); return result; }
                advanceTo(end + 1);
            } else if (peek("</")) {
                const int end = m_s.indexOf(QLatin1Char('>'), m_pos);
                if (end < 0) { fail(QObject::tr("An end tag is never closed.")); return result; }
                const QString name = m_s.mid(m_pos + 2, end - m_pos - 2).trimmed();
                if (stack.empty() || stack.back()->tag != name)
                    { fail(QObject::tr("The end tag </%1> doesn't match an open element.").arg(name)); return result; }
                finishText(stack.back());
                advanceTo(end + 1);
                stack.pop_back();
            } else if (peek("<")) {
                if (root && stack.empty()) { fail(QObject::tr("There is more than one root element.")); return result; }
                bool selfClosing = false;
                Node *node = readStartTag(selfClosing, fail, result);
                if (!node) return result;
                // The typed script language was called mgs.
                if (node->tag == QLatin1String("script"))
                    for (Attr &a : node->attrs)
                        if (a.name == QLatin1String("type") && a.value == QLatin1String("mgs")) a.value = QStringLiteral("muis");
                if (stack.empty()) root.reset(node);
                else addChild(stack.back(), node);
                if (!selfClosing) stack.push_back(node);

            } else {
                const int next = m_s.indexOf(QLatin1Char('<'), m_pos);
                const int end = next < 0 ? int(m_s.size()) : next;
                const QString raw = m_s.mid(m_pos, end - m_pos);
                if (stack.empty()) {
                    if (!raw.trimmed().isEmpty()) { fail(QObject::tr("Text outside the root element.")); return result; }
                } else if (!stack.back()->cdata) {
                    stack.back()->text += decode(raw);
                }
                advanceTo(end);
            }
        }
        if (!stack.empty())
            { fail(QObject::tr("The element <%1> is never closed.").arg(stack.back()->tag)); return result; }
        if (!root) { fail(QObject::tr("The file has no elements.")); return result; }
        // Files and clipboard text from before the rename to mUI use the old names.
        if (root->tag == QLatin1String("mgui")) root->tag = QStringLiteral("mui");
        else if (root->tag == QLatin1String("mguiproj")) root->tag = QStringLiteral("muiproj");
        result.root = std::move(root);
        return result;
    }

private:
    bool peek(const char *s) const { return m_s.mid(m_pos, int(strlen(s))) == QLatin1String(s); }

    void advanceTo(int to)
    {
        for (; m_pos < to && m_pos < m_s.size(); ++m_pos)
            if (m_s[m_pos] == QLatin1Char('\n')) ++m_line;
    }


    void addChild(Node *parent, Node *child)
    {
        child->parent = parent;
        parent->children.append(child);
    }

    // Text is trimmed, except in a CDATA section, where the author owns the spacing.
    void finishText(Node *n)
    {
        if (!n->cdata) n->text = n->text.trimmed();
    }

    static QString decode(const QString &raw)
    {
        if (!raw.contains(QLatin1Char('&'))) return raw;
        QString out;
        out.reserve(raw.size());
        for (int i = 0; i < raw.size(); ++i) {
            if (raw[i] != QLatin1Char('&')) { out += raw[i]; continue; }
            const int semi = raw.indexOf(QLatin1Char(';'), i);
            if (semi < 0 || semi - i > 10) { out += raw[i]; continue; }
            const QString name = raw.mid(i + 1, semi - i - 1);
            QString repl;
            if (name == QLatin1String("lt")) repl = QStringLiteral("<");
            else if (name == QLatin1String("gt")) repl = QStringLiteral(">");
            else if (name == QLatin1String("amp")) repl = QStringLiteral("&");
            else if (name == QLatin1String("quot")) repl = QStringLiteral("\"");
            else if (name == QLatin1String("apos")) repl = QStringLiteral("'");
            else if (name.startsWith(QLatin1Char('#'))) {
                bool ok = false;
                const uint cp = name.startsWith(QLatin1String("#x")) ? name.mid(2).toUInt(&ok, 16)
                                                                      : name.mid(1).toUInt(&ok, 10);
                if (ok && cp > 0) repl = QString::fromUcs4(reinterpret_cast<const char32_t *>(&cp), 1);
            }
            if (repl.isEmpty()) { out += raw[i]; continue; }
            out += repl;
            i = semi;
        }
        return out;
    }

    static void readDevice(const QString &body, DeviceSettings &d)
    {
        static const QRegularExpression re(QStringLiteral("(\\w+)\\s*=\\s*\"([^\"]*)\""));
        auto it = re.globalMatch(body);
        while (it.hasNext()) {
            const auto m = it.next();
            const QString k = m.captured(1), v = m.captured(2);
            if (k == QLatin1String("width")) d.width = qBound(8, v.toInt(), 4096);
            else if (k == QLatin1String("height")) d.height = qBound(8, v.toInt(), 4096);
            else if (k == QLatin1String("format")) d.format = v;
        }
    }

    template <class Fail>
    Node *readStartTag(bool &selfClosing, Fail &fail, XmlResult &)
    {
        int i = m_pos + 1;
        auto isNameChar = [](QChar c) {
            return c.isLetterOrNumber() || c == QLatin1Char('_') || c == QLatin1Char('-') ||
                   c == QLatin1Char(':') || c == QLatin1Char('.');
        };
        auto skipSpace = [&]() { while (i < m_s.size() && m_s[i].isSpace()) ++i; };

        const int nameStart = i;
        while (i < m_s.size() && isNameChar(m_s[i])) ++i;
        if (i == nameStart) { fail(QObject::tr("A '<' isn't followed by an element name.")); return nullptr; }
        std::unique_ptr<Node> node(new Node(m_s.mid(nameStart, i - nameStart)));

        for (;;) {
            skipSpace();
            if (i >= m_s.size()) { fail(QObject::tr("The tag <%1> is never closed.").arg(node->tag)); return nullptr; }
            if (m_s[i] == QLatin1Char('>')) { selfClosing = false; ++i; break; }
            if (m_s[i] == QLatin1Char('/') && i + 1 < m_s.size() && m_s[i + 1] == QLatin1Char('>')) {
                selfClosing = true;
                i += 2;
                break;
            }
            const int aStart = i;
            while (i < m_s.size() && isNameChar(m_s[i])) ++i;
            if (i == aStart) { fail(QObject::tr("An unexpected character in the tag <%1>.").arg(node->tag)); return nullptr; }
            Attr a;
            a.name = m_s.mid(aStart, i - aStart);
            skipSpace();
            if (i < m_s.size() && m_s[i] == QLatin1Char('=')) {
                ++i;
                skipSpace();
                if (i >= m_s.size() || (m_s[i] != QLatin1Char('"') && m_s[i] != QLatin1Char('\''))) {
                    fail(QObject::tr("The value of '%1' needs quotes.").arg(a.name));
                    return nullptr;
                }
                const QChar quote = m_s[i++];
                const int vEnd = m_s.indexOf(quote, i);
                if (vEnd < 0) { fail(QObject::tr("The value of '%1' is never closed.").arg(a.name)); return nullptr; }
                a.value = decode(m_s.mid(i, vEnd - i));
                i = vEnd + 1;
            } else {
                a.bare = true;
            }
            node->attrs.append(a);
        }
        advanceTo(i);
        return node.release();
    }

    const QString &m_s;
    int m_pos = 0;
    int m_line = 1;
};

// ------------------------------------------------------------------- writer

QString escape(const QString &s, bool attribute)
{
    QString out;
    out.reserve(s.size());
    for (QChar c : s) {
        if (c == QLatin1Char('&')) out += QLatin1String("&amp;");
        else if (c == QLatin1Char('<')) out += QLatin1String("&lt;");
        else if (c == QLatin1Char('>')) out += QLatin1String("&gt;");
        else if (attribute && c == QLatin1Char('"')) out += QLatin1String("&quot;");
        else out += c;
    }
    return out;
}

void writeNode(QString &out, const Node *n, int level)
{
    const QString pad(level * 2, QLatin1Char(' '));
    if (!n->isElement()) {
        out += pad + QLatin1String("<!-- ") + n->text + QLatin1String(" -->\n");
        return;
    }
    out += pad + QLatin1Char('<') + n->tag;
    for (const Attr &a : n->attrs) {
        out += QLatin1Char(' ') + a.name;
        if (!(a.bare && a.value.isEmpty())) out += QLatin1String("=\"") + escape(a.value, true) + QLatin1Char('"');
    }
    const bool hasText = n->cdata ? !n->text.isEmpty() : !n->text.trimmed().isEmpty();
    if (n->children.isEmpty() && !hasText) {
        out += QLatin1String("/>\n");
    } else if (n->children.isEmpty()) {
        out += QLatin1Char('>');
        out += n->cdata ? QLatin1String("<![CDATA[") + n->text + QLatin1String("]]>") : escape(n->text, false);
        out += QLatin1String("</") + n->tag + QLatin1String(">\n");
    } else {
        out += QLatin1String(">\n");
        if (hasText) out += QString((level + 1) * 2, QLatin1Char(' ')) + escape(n->text, false) + QLatin1Char('\n');
        for (const Node *c : n->children) writeNode(out, c, level + 1);
        out += pad + QLatin1String("</") + n->tag + QLatin1String(">\n");
    }
}

}  // namespace

namespace XmlIO {

XmlResult parse(const QString &xml)
{
    // A line ends with one line feed, as XML asks. A file that was saved on Windows has a carriage return too, which the
    // editors would drop, and the screen would look changed as soon as it opened.
    QString text = xml;
    text.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    return Reader(text).run();
}

QString writeFragment(const Node *node, int indent)
{
    QString out;
    writeNode(out, node, indent);
    return out;
}

QString write(const Node *root, const DeviceSettings &d)
{
    QString out = QStringLiteral("<?mui-studio width=\"%1\" height=\"%2\" format=\"%3\"?>\n")
                      .arg(d.width).arg(d.height).arg(d.format);
    writeNode(out, root, 0);
    return out;
}

bool load(Document &doc, const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = f.errorString();
        return false;
    }
    XmlResult r = parse(QString::fromUtf8(f.readAll()));
    if (!r.ok()) {
        if (error) *error = QObject::tr("Line %1: %2").arg(r.errorLine).arg(r.error);
        return false;
    }
    doc.reset(r.root.release(), r.device);
    doc.setPath(path);
    doc.markSaved();
    return true;
}

bool save(Document &doc, const QString &path, QString *error)
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error) *error = f.errorString();
        return false;
    }
    f.write(write(doc.root(), doc.device()).toUtf8());
    if (!f.commit()) {
        if (error) *error = f.errorString();
        return false;
    }
    doc.setPath(path);
    doc.markSaved();
    return true;
}

}  // namespace XmlIO
