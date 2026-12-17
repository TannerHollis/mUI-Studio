#include "ui/ScriptHighlighter.h"

#include "core/ScriptSyntax.h"
#include "ui/ThemeManager.h"

ScriptHighlighter::ScriptHighlighter(QTextDocument *document) : QSyntaxHighlighter(document)
{
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, &QSyntaxHighlighter::rehighlight);
}

void ScriptHighlighter::setIds(const QSet<QString> &ids)
{
    if (ids == m_ids) return;
    m_ids = ids;
    rehighlight();
}

void ScriptHighlighter::setTyped(bool typed)
{
    if (typed == m_typed) return;
    m_typed = typed;
    rehighlight();
}

void ScriptHighlighter::highlightBlock(const QString &text)
{
    using ScriptSyntax::Kind;
    const ThemeColors &c = ThemeManager::instance().colors();
    bool inComment = previousBlockState() == 1;
    const QList<ScriptSyntax::Span> spans = m_typed ? ScriptSyntax::highlightTypedLine(text, m_ids, inComment) : ScriptSyntax::highlightLine(text, m_ids);
    setCurrentBlockState(inComment ? 1 : 0);
    for (const ScriptSyntax::Span &s : spans) {
        QTextCharFormat f;
        switch (s.kind) {
        case Kind::Keyword: f.setForeground(c.syntaxKeyword); f.setFontWeight(QFont::DemiBold); break;
        case Kind::Builtin: f.setForeground(c.syntaxBuiltin); break;
        case Kind::String: f.setForeground(c.syntaxString); break;
        case Kind::Number: f.setForeground(c.syntaxNumber); break;
        case Kind::Comment: f.setForeground(c.syntaxComment); f.setFontItalic(true); break;
        case Kind::Element: f.setForeground(c.syntaxElement); break;
        case Kind::Member: f.setForeground(c.syntaxMember); break;
        }
        setFormat(s.start, s.length, f);
    }
}
