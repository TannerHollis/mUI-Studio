// SPDX-License-Identifier: GPL-3.0-only
// Colors the text of a script. The rules are in core/ScriptSyntax, and the colors
// come from ThemeManager.
#pragma once

#include <QSet>
#include <QSyntaxHighlighter>

// Qt calls it from the GUI thread when the text changes.
class ScriptHighlighter : public QSyntaxHighlighter {
    Q_OBJECT
public:
    explicit ScriptHighlighter(QTextDocument *document);

    // Sets the ids of the elements on the open screen, which get their own color.
    void setIds(const QSet<QString> &ids);

    // Colors the typed script language instead.

protected:
    void highlightBlock(const QString &text) override;

private:
    QSet<QString> m_ids;

};
