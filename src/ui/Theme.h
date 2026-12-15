// Visual Studio style themes: flat panes, thin dividers, and one blue accent.
#pragma once

#include <QColor>
#include <QIcon>
#include <QString>

class QApplication;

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
};

namespace Theme {

enum class Mode { System, Dark, Light };

const ThemeColors &colors();
void apply(QApplication &app, Mode mode);
Mode load();
void save(Mode mode);

}  // namespace Theme

namespace Icons {

// Loads a glyph from the resources and paints it in `color`, so that one set
// of drawings serves both themes. Pass an invalid color for the theme text color.
QIcon get(const QString &name, const QColor &color = QColor());
QPixmap pixmap(const QString &name, int size, const QColor &color, qreal dpr);

}  // namespace Icons
