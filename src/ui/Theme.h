// Visual Studio style themes: flat panes, thin dividers, and one blue accent.
// ThemeManager (ui/ThemeManager.h) switches them at run time.
#pragma once

#include <QColor>
#include <QIcon>
#include <QString>

class QApplication;

// Every color that Studio paints with, for one theme.
struct ThemeColors {
    QColor window;          // tool windows and chrome
    QColor editor;          // the editing surface and text boxes
    QColor workspace;       // behind the design surface
    QColor border;
    QColor text;
    QColor textDim;
    QColor hover;
    QColor selection;       // a selected row
    QColor accent;
    QColor accentText;
    bool dark = true;

    // Status colors, for messages and meters.
    QColor error;
    QColor warning;
    QColor success;

    // The text editor.
    QColor gutter;          // behind the line numbers
    QColor gutterText;
    QColor currentLine;
    QColor matchingBracket;
    QColor errorUnderline;

    // Syntax colors.
    QColor syntaxKeyword;
    QColor syntaxBuiltin;   // a function that the language provides
    QColor syntaxString;
    QColor syntaxNumber;
    QColor syntaxComment;
    QColor syntaxElement;   // the id of an element on the open screen
    QColor syntaxMember;    // what follows a dot
};

namespace Theme {

enum class Mode { System, Dark, Light };

const ThemeColors &colors();
void apply(QApplication &app, Mode mode);
Mode load();
void save(Mode mode);

}  // namespace Theme

// Call these from the GUI thread only.
namespace Icons {

// Loads a glyph from the resources and paints it in `color`, so that one set
// of drawings serves both themes. Pass an invalid color for the theme text color.
QIcon get(const QString &name, const QColor &color = QColor());
// The same glyph as a pixmap of `size` device-independent pixels, drawn for a screen with the pixel ratio `dpr`.
QPixmap pixmap(const QString &name, int size, const QColor &color, qreal dpr);

}  // namespace Icons
